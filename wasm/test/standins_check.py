#!/usr/bin/env python3
"""
Check HamClock's rig control, rotator and gpsd links against standins.py, through HamClock's
RESTful API. Works with the browser build (through the launcher or devserver.py) and with a native
HamClock alike, at any size. Python 3 standard library only.

SET UP HAMCLOCK FIRST (once; HamClock keeps these settings)

  In HamClock's Setup:
    page 1, next to DE's location:   or use gpsd?  Yes     host  localhost     follow?  Yes
    page 3:                          rotctld?      Yes     port  4533          host     localhost
                                     rigctld?      Yes     port  4532          host     localhost
                                     flrig?        Yes     port  12345         host     localhost
                                     Radio:        Control
  Any you leave off are skipped. Keep HamClock's RESTful API on: the launcher's REST Server Settings
  (on, port 8080, by default), or a native HamClock's -e option.

  Real rigctld, rotctld, flrig or gpsd running on this computer? Stop them first, or the stand-ins
  can't take their ports.

RUN

    python3 wasm/test/standins_check.py                  HamClock's RESTful API at localhost:8080
    python3 wasm/test/standins_check.py --rest http://localhost:8081
    python3 wasm/test/standins_check.py --gps-follow     also wait (up to 5 1/2 min) to see DE
                                                         follow the GPS when it moves

  It starts the stand-ins (or uses ones already running), waits for HamClock to connect, then
  checks each link and prints PASS, FAIL or SKIP, with what to look at. Close HamClock's menus
  first: HamClock refuses RESTful changes while one is open.

  gpsd: HamClock asks gpsd when it starts and every 5 minutes after. If the gpsd check says it's
  waiting, reload the HamClock tab (or restart HamClock) while it waits.

WHAT IT CHANGES, AND PUTS BACK

  - The GPS starts where DE already is, so DE doesn't move (--gps-follow moves it, then puts DE
    back).
  - It borrows a pane for On the Air and one for Rotator if they aren't showing, and puts the
    panes back as they were.
  - Tapping an On the Air spot tunes the (stand-in) radios and moves DX to the spot; DX is put
    back. If On the Air's "show bio" option is on, the tap also opens the spot's QRZ page. If the
    DX box was showing a satellite, it shows DX afterwards: choose the satellite again to get it
    back.
  - It keys the stand-in radio for a few seconds (ON THE AIR), turns the stand-in rotator, and
    leaves the Rotator pane stopped.
"""
import argparse, json, os, re, subprocess, sys, threading, time, urllib.error, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'ESPHamClock', 'test'))
from hctest import Frame, PANE_X0      # noqa: E402  HamClock's own REST test, in this repository

results = []                            # (name, PASS | FAIL | SKIP)
last_dx_change = 0.0                    # when this last moved DX: HamClock then shows DX's weather for
DX_WX_SECS = 21                         # 20 s in one pane, which ignores taps meanwhile (DXPATH_LINGER)


def report(name, outcome, note=''):
    results.append((name, outcome))
    print(f'{outcome:4}  {name}' + (f'\n        {note}' if note else ''), flush=True)


def check(name, ok, why_not='', note=''):
    report(name, 'PASS' if ok else 'FAIL', note if ok else why_not)
    return ok


# ---- HamClock and the stand-ins -------------------------------------------------------------

def rest(path, raw=False):
    """(status, body) from HamClock's RESTful API"""
    try:
        with urllib.request.urlopen(REST + path, timeout=30) as r:
            data = r.read()
            return r.status, data if raw else data.decode('utf-8', 'replace')
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode('utf-8', 'replace')
    except OSError as e:
        return 0, str(e)


def rest_ok(path):
    code, body = rest(path)
    if code != 200:
        raise RuntimeError(f'HamClock refused {path}: {body.strip()}'
                           + (' (is one of its menus open? close it and run again)' if 'Unknown' in body else ''))
    return body


def capture():
    code, data = rest('/get_capture.bmp', raw=True)
    if code != 200:
        raise RuntimeError(f'no screen capture from HamClock: {data}')
    return Frame.from_bmp(data)


def ctl(path='', **setv):
    if setv:
        req = urllib.request.Request(f'{CTL}/set?' + urllib.parse.urlencode(setv), data=b'', method='POST')
    else:
        req = urllib.request.Request(f'{CTL}/{path}')
    with urllib.request.urlopen(req, timeout=5) as r:
        return json.loads(r.read())


def wait_for(fn, secs, step=0.5):
    t0 = time.time()
    while time.time() - t0 < secs:
        v = fn()
        if v:
            return v
        time.sleep(step)
    return fn()


def config_line(key):
    m = re.search(rf'^{key}\s+(.*)$', rest_ok('/get_config.txt'), re.M)
    return m.group(1).strip() if m else ''


def latlng(path, prefix):
    m = re.search(rf'{prefix}_lat\s+(-?[\d.]+).*?{prefix}_lng\s+(-?[\d.]+)', rest_ok(path), re.S)
    return (float(m.group(1)), float(m.group(2))) if m else None


def panes():
    """{pane: [current choice, then the others it rotates through]}"""
    return {int(n): ch.split(' rotating in ')[0].split()       # "... rotating in 12 seconds" ends a rotating pane
            for n, ch in re.findall(r'^Pane(\d)\s+(.*)$', rest_ok('/get_config.txt'), re.M)}


def borrow_pane(choice, avoid=()):
    """show choice in a pane: where it already shows or rotates, else pane 1 (or 2, 3).
    Returns (pane, its choices to put back, or None if nothing was changed)"""
    now = panes()
    for p, ch in now.items():
        if p and ch and ch[0] == choice:
            return p, None
    p = next((p for p, ch in now.items() if p and choice in ch and p not in avoid), None)
    if p is None:
        p = next(p for p in (1, 2, 3) if p not in avoid)
    rest_ok(f'/set_pane?Pane{p}={choice}')
    return p, now.get(p)


def dx_weather_pane():
    """the pane HamClock shows DX's weather in for 20 s after DX moves, ignoring taps there meanwhile:
    the one with DX_Wx in its rotation, else pane 1; none if DX_Wx is already showing"""
    now = panes()
    if any(ch[:1] == ['DX_Wx'] for ch in now.values()):
        return None
    return next((p for p, ch in now.items() if p and 'DX_Wx' in ch), 1)


def pane_box(frame, p):
    """pane p's list or contents, below its title, in the capture's own pixels"""
    sx, sy = frame.w / 800, frame.h / 480
    return (int((PANE_X0[p] + 2) * sx), int(47 * sy), int((PANE_X0[p] + 150) * sx), int(146 * sy))


def wait_drawn(p, secs):
    """wait until pane p has something in it and has stopped changing"""
    t0 = time.time()
    while time.time() - t0 < secs:
        a = capture()
        box = pane_box(a, p)
        time.sleep(1.5)
        b = capture()
        filled = a.nonblack(box) / ((box[2] - box[0]) * (box[3] - box[1]))
        if filled > 0.03 and changed(a, b, box) < 0.02:
            return True
    return False


def put_back_pane(p, original):
    if original and original != ['off']:
        code, body = rest(f'/set_pane?Pane{p}={",".join(original)}')
        if code != 200:
            print(f"      note: couldn't put pane {p} back to {','.join(original)}: {body.strip()}")


def changed(a, b, box):
    """fraction of the pixels in box (x0, y0, x1, y1, capture pixels) that differ"""
    n = d = 0
    for y in range(box[1], box[3]):
        ra, rb = a.row(y), b.row(y)
        for x in range(box[0], box[2]):
            n += 1
            d += ra[x] != rb[x]
    return d / max(n, 1)


def rig_mode(spot_mode, hz, hamlib):
    """the mode HamClock asks a radio for, as radio.cpp's spotModeToRigMode; None: left alone"""
    m = spot_mode.upper()
    if m in ('CW', 'USB', 'LSB', 'FM', 'AM'):
        return m
    if m in ('SSB', 'PHONE'):
        return 'LSB' if hz < 10e6 and not 5.2e6 <= hz <= 5.5e6 else 'USB'
    if m in ('FT8', 'FT4', 'DIGI', 'DATA', 'JT65', 'JT9', 'PSK31', 'PSK', 'MSK144', 'Q65'):
        return 'PKTUSB' if hamlib else 'USB'
    if m == 'RTTY':
        return 'RTTY' if hamlib else 'USB'
    return None


# ---- the checks -----------------------------------------------------------------------------

def check_radios():
    st = wait_for(lambda: (lambda s: s if s['rig']['connections'] and s['flrig']['connections'] else None)(ctl()), 20)
    st = ctl()
    on = {'rig': st['rig']['connections'] > 0, 'flrig': st['flrig']['connections'] > 0}
    if on['rig']:
        check('rigctld: HamClock connected and polls PTT', wait_for(lambda: '+\\get_ptt' in ctl('rig')['cmds'], 6),
              'connected, but no PTT polls within 6 s')
    else:
        report('rigctld', 'SKIP', "HamClock didn't connect within 20 s. Setup page 3: rigctld? Yes, port 4532, "
               'host localhost')
    if on['flrig']:
        check('flrig: HamClock connected and polls PTT',
              wait_for(lambda: 'rig.get_ptt(0:int)' in ctl('flrig')['cmds'], 6), 'connected, but no PTT polls within 6 s')
    else:
        report('flrig', 'SKIP', "HamClock didn't connect within 20 s. Setup page 3: flrig? Yes, port 12345, "
               'host localhost')
    return on


def check_ptt():
    before = capture()
    sx, sy = before.w / 800, before.h / 480        # captures are at the build's size, taps at 800x480
    box = (int(20 * sx), int(5 * sy), int(220 * sx), int(45 * sy))
    ctl(ptt=1)
    time.sleep(4)
    keyed = capture()
    ctl(ptt=0)
    time.sleep(4)
    on, off = changed(before, keyed, box), changed(before, capture(), box)
    check('PTT: the callsign shows ON THE AIR while keyed, and comes back after', on > 0.3 and off < 0.1,
          f'{on:.0%} of the callsign changed when keyed, {off:.0%} still changed after',
          f'{on:.0%} of the callsign changed when keyed')


def check_spot(on, dx0):
    """tap the first On the Air spot: both radios should tune to it. Returns the pane it used"""
    code, txt = rest('/get_ontheair.txt')
    if code != 200:
        report('spot click', 'SKIP', f'no On the Air spots from the backend yet ({txt.strip()})')
        return None
    global last_dx_change
    p, orig = borrow_pane('On_The_Air')
    try:
        drawn = wait_drawn(p, 20)
        spots = []                                  # (kHz, mode) as get_ontheair.txt lists them
        for line in rest_ok('/get_ontheair.txt').splitlines()[1:]:
            f = line.split()
            try:
                spots.append((float(f[0]), f[3] if len(f) >= 10 else ''))
            except (ValueError, IndexError):
                pass
        dx_before = latlng('/get_dx.txt', 'DX')

        def dx_moved():
            d = latlng('/get_dx.txt', 'DX')
            return d and dx_before and (abs(d[0] - dx_before[0]) > 0.01 or abs(d[1] - dx_before[1]) > 0.01)
        moved = False
        for attempt in (1, 2):                      # a tap HamClock missed gets one more try
            ctl(clear='rig,flrig')
            seen = capture()
            # the first spot's frequency: a tap on a callsign too long for its column shows it in
            # full as a tooltip instead of engaging the spot, so leave the callsign column alone
            rest_ok(f'/set_touch?x={PANE_X0[p] + 15}&y=52')
            if wait_for(dx_moved, 5):
                moved = True
                last_dx_change = time.time()
                break
            time.sleep(3)
        if not moved:
            pic = os.path.abspath('standins_check-spot.png')
            seen.save_png(pic)
            report('spot click', 'FAIL', "tapped the first spot in On the Air twice, but DX didn't move, so the "
                   f"tap didn't land on a spot{'' if drawn else ' (the list never settled)'}. What the screen "
                   f'showed as it tapped (pane {p}): {pic}')
            return p

        def tuned(s):
            return ((not on['rig'] or '+\\get_freq' in s['rig']['cmds']) and
                    (not on['flrig'] or any(c.startswith('rig.get_vfoA') for c in s['flrig']['cmds'])))
        got = wait_for(lambda: tuned(ctl()), 10)
        st = ctl()
        for dev, name in (('rig', 'rigctld'), ('flrig', 'flrig')):
            if not on[dev]:
                continue
            hz, mode = st[dev]['freq'], st[dev]['mode']
            match = [m for k, m in spots if abs(k - hz / 1000) < 0.6]
            if not check(f'spot click: {name} tuned to the spot', got and match,
                         f'{name} is at {hz} Hz, which is none of the spots' if got else
                         "the tap landed (DX moved), but no tuning commands arrived: is Setup's Radio: "
                         'set to Control?', f'{hz / 1000:.1f} kHz'):
                continue
            want = {rig_mode(m, hz, dev == 'rig') for m in match} - {None}
            if want:
                check(f'spot click: {name} mode matches the spot', mode in want,
                      f'{name} is in {mode}, expected {" or ".join(sorted(want))} for a {match[0]} spot',
                      f'{mode} for a {match[0]} spot')
    finally:
        put_back_pane(p, orig)
        if dx0:
            rest(f'/set_newdx?lat={dx0[0]}&lng={dx0[1]}')
            last_dx_change = time.time()
    return p


def check_rotator(connected_before=False):
    wxp = dx_weather_pane()
    p, orig = borrow_pane('Rotator', avoid=(wxp,) if wxp else ())
    try:
        # for 20 s after DX moves, HamClock shows DX's weather in that pane instead, ignoring taps there
        # and closing a rotator connection meanwhile
        left = DX_WX_SECS - (time.time() - last_dx_change)
        if p == wxp and left > 0:
            print(f'      waiting {left:.0f} s: for 20 s after DX moves, HamClock shows its weather in pane {p}')
            time.sleep(left + 3)
        if not wait_for(lambda: ctl('rot')['connections'], 15):
            report('rotctld', 'SKIP', "HamClock didn't connect within 15 s of showing the Rotator pane. Setup "
                   'page 3: rotctld? Yes, port 4533, host localhost')
            return
        cmds = wait_for(lambda: (lambda c: c if all(k in c for k in ('+\\get_info', '+\\get_pos', '+\\dump_caps'))
                                 else None)(ctl('rot')['cmds']), 10)
        if cmds or not connected_before:
            check('rotctld: HamClock connected and asks get_info, get_pos, dump_caps', bool(cmds),
                  f"only {sorted(set(ctl('rot')['cmds']))[:4]}")
        else:                   # it connected before this ran; get_info and dump_caps come only then
            check('rotctld: HamClock connected (before this check) and polls the position',
                  wait_for(lambda: '+\\get_pos' in ctl('rot')['cmds'], 5), 'no get_pos polls within 5 s')

        def hc_az():
            m = re.match(r'(stopped|active), (auto|manual) @ (-?[\d.]+)', config_line('Rotator'))
            return (m.group(1), m.group(2), float(m.group(3))) if m else None

        def set_pos_az():
            got = [c for c in ctl('rot')['cmds'] if c.startswith('+\\set_pos')]
            return float(got[-1].split()[1]) if got else None
        st = wait_for(hc_az, 5)
        if not st:
            report('rotator', 'FAIL', f"get_config.txt says Rotator: {config_line('Rotator') or 'nothing'}")
            return
        if st[1] == 'auto':
            report('rotator arrows', 'SKIP', 'the Rotator pane is tracking (Auto): tap Auto to stop it, and run again')
        else:
            # the arrows: release Stop (HamClock then sends the rotator to its last target), let it
            # get there, then the big clockwise arrow moves the target 20 degrees on
            x0 = PANE_X0[p]
            ctl(clear='rot')
            if st[0] == 'stopped':
                rest_ok(f'/set_touch?x={x0 + 44}&y=135')
            aim = wait_for(set_pos_az, 4) or ctl('rot')['az']
            wait_for(lambda: abs(ctl('rot')['az'] - aim) < 0.1, 40)
            ctl(clear='rot')
            rest_ok(f'/set_touch?x={x0 + 115}&y=74')
            want = (aim + 20) % 360
            got = wait_for(set_pos_az, 6)
            check('rotator arrow: HamClock asks for 20 degrees on', got is not None and abs(got - want) < 0.6,
                  f"asked for {got}, expected {want:g} (HamClock says {hc_az()})", f'set_pos {got:g}' if got else '')
            reached = wait_for(lambda: abs(ctl('rot')['az'] - want) < 0.1, 20) and \
                wait_for(lambda: (lambda s: s and abs(s[2] - want) < 0.6)(hc_az()), 6)
            check('rotator arrow: the rotator turns and HamClock follows it', bool(reached),
                  f"rotator at {ctl('rot')['az']:.0f}, HamClock says {hc_az()}")
            rest_ok(f'/set_touch?x={x0 + 44}&y=135')    # Stop again, as it was
            if not wait_for(lambda: hc_az()[0] == 'stopped', 6):
                print("      note: the Rotator pane didn't go back to Stop; tap Stop yourself")
        # turned by hand at the rotator's own controls: HamClock reads the new position
        az = ctl('rot')['az']
        target = az + 30 if az < 300 else az - 30
        ctl(rot_az=target)
        seen = wait_for(lambda: (lambda s: s if s and abs(s[2] - target) < 0.6 else None)(hc_az()), 6)
        check('rotator turned by hand: HamClock reads the new position', bool(seen),
              f'turned to {target:.0f}, HamClock says {hc_az()}', f'{target:.0f} degrees')
    finally:
        put_back_pane(p, orig)


def check_gpsd(de0, gps_wait, follow):
    setup = config_line('GPSD')
    if 'location' not in setup:
        report('gpsd', 'SKIP', f"HamClock isn't using gpsd for its location (get_config.txt says GPSD {setup}). "
               'Setup page 1: or use gpsd? Yes, host localhost, follow? Yes')
        return
    if not ctl('gpsd')['connections']:
        print(f'      waiting up to {gps_wait} s for HamClock to ask gpsd: reload the HamClock tab (or restart '
              'HamClock) to make it ask now', flush=True)
    if not wait_for(lambda: ctl('gpsd')['connections'], gps_wait, 1):
        report('gpsd', 'SKIP', f"HamClock didn't ask gpsd within {gps_wait} s; it asks when it starts and every "
               '5 minutes: reload the HamClock tab while this waits, or use --gps-wait 330')
        return
    check('gpsd: HamClock asked with ?WATCH and ?POLL',
          any('?WATCH' in c and '?POLL' in c for c in ctl('gpsd')['cmds']), f"asked {ctl('gpsd')['cmds'][:2]}")
    de = latlng('/get_de.txt', 'DE')
    check('gpsd: DE is at the GPS position', de and abs(de[0] - de0[0]) < 0.05 and abs(de[1] - de0[1]) < 0.05,
          f'DE is at {de}, the GPS at {de0}', f'{de[0]:.2f}, {de[1]:.2f}')
    if follow:
        moved = (de0[0] + 0.3, de0[1])              # about 20 miles north
        ctl(gps_lat=moved[0], gps_lon=moved[1])
        print('      moved the GPS 20 miles north; HamClock follows within 5 minutes ...', flush=True)
        de = wait_for(lambda: (lambda d: d if d and abs(d[0] - moved[0]) < 0.05 else None)(latlng('/get_de.txt', 'DE')),
                      330, 5)
        check('gpsd: DE follows the GPS when it moves', bool(de), 'DE stayed put for 5 1/2 minutes')
        ctl(gps_lat=de0[0], gps_lon=de0[1])
        rest(f'/set_newde?lat={de0[0]}&lng={de0[1]}')


# ---- main -----------------------------------------------------------------------------------------

def main():
    global REST, CTL
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--rest', default='http://localhost:8080', help="HamClock's RESTful API (default %(default)s)")
    ap.add_argument('--control', type=int, default=4599, help="the stand-ins' control port (default %(default)s)")
    ap.add_argument('--gps-wait', type=int, default=60, metavar='SEC',
                    help='how long to wait for HamClock to ask gpsd (default %(default)s)')
    ap.add_argument('--gps-follow', action='store_true', help='also check DE follows the GPS (up to 5 1/2 min)')
    ap.add_argument('--keep', action='store_true', help='leave the stand-ins running afterwards')
    args = ap.parse_args()
    REST, CTL = args.rest.rstrip('/'), f'http://127.0.0.1:{args.control}'

    code, body = rest('/get_sys.txt')
    if code != 200:
        sys.exit(f"Can't reach HamClock's RESTful API at {REST} ({body.strip()[:80]}). Is HamClock running, with "
                 'its tab open for the browser build, and the RESTful API on? --rest gives another address.')
    print(f'HamClock at {REST}')
    de0, dx0 = latlng('/get_de.txt', 'DE'), latlng('/get_dx.txt', 'DX')
    standins = None
    try:
        ctl()
        print(f'using the stand-ins already running (control port {args.control})')
    except OSError:
        cmd = [sys.executable, os.path.join(HERE, 'standins.py'), '--control', str(args.control)]
        if de0:
            cmd += ['--gps', f'{de0[0]},{de0[1]}']
        standins = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        first = standins.stdout.readline().strip()
        if not first.startswith('stand-ins on'):
            sys.exit(f"The stand-ins couldn't start: {first} {standins.stdout.read().strip()}")
        print(first)
        threading.Thread(target=lambda: [None for _ in standins.stdout], daemon=True).start()   # drain
    if de0:
        ctl(gps_lat=de0[0], gps_lon=de0[1])
    ctl(ptt=0)
    rot_before = ctl('rot')['connections'] > 0
    print('waiting for HamClock to connect ...\n', flush=True)
    try:
        on = check_radios()
        if on['rig'] or on['flrig']:
            check_ptt()
            check_spot(on, dx0)
        check_rotator(connected_before=rot_before)
        if de0:
            check_gpsd(de0, args.gps_wait, args.gps_follow)
    except RuntimeError as e:
        report('stopped early', 'FAIL', str(e))
    finally:
        try:
            ctl(ptt=0)
        except OSError:
            pass
        if standins and not args.keep:
            standins.terminate()
    n = {k: sum(1 for _, o in results if o == k) for k in ('PASS', 'FAIL', 'SKIP')}
    print(f"\n{n['PASS']} passed, {n['FAIL']} failed, {n['SKIP']} skipped")
    sys.exit(1 if n['FAIL'] else 0)


if __name__ == '__main__':
    main()
