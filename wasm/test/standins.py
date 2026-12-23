#!/usr/bin/env python3
"""
Stand-ins for rigctld, rotctld, flrig and gpsd, for trying HamClock's rig control, rotator and GPS
links without a radio, rotator or GPS. Each answers as the real program does (hamlib's extended
replies, flrig's XML-RPC as XmlRpc++ sends it, gpsd's JSON) and shows what HamClock asks of it.
Works with the browser build and with a native HamClock alike. Python 3 standard library only.

QUICK START

    python3 standins.py

  then in HamClock's Setup turn on, each at host localhost with its usual port:
    rigctld (4532) or flrig (12345)  and set Radio: to Control, so clicking a spot tunes the radio
    rotctld (4533)                   and show the Rotator pane; tap Stop to release it, then the arrows
    gpsd                             for DE's location (the browser build keeps the computer's clock)

  Commands HamClock sends are printed as they arrive. The once-a-second PTT and position polls are
  left out unless you add --show-polls.

THE CONTROL PORT (4599, for you, not HamClock)

    curl localhost:4599                 everything: frequency, mode, PTT, rotator, GPS, recent commands
    curl localhost:4599/rig             just one: rig (rigctld), flrig, rot (rotctld) or gpsd
    curl -s localhost:4599/flrig | python3 -m json.tool      the same, tidied

    curl -X POST 'localhost:4599/set?ptt=1'                  key the radio: HamClock shows ON THE AIR
    curl -X POST 'localhost:4599/set?ptt=0'                  and unkey it
    curl -X POST 'localhost:4599/set?ptt=1'; sleep 5; curl -X POST 'localhost:4599/set?ptt=0'
                                                             a five second over
    curl -X POST 'localhost:4599/set?freq=14074000&mode=PKTUSB'
                                                             turn the VFO knob, as if by hand
    curl -X POST 'localhost:4599/set?rot_az=270&rot_el=10'   swing the rotator, as if from its own
                                                             control box; the Rotator pane follows
    curl -X POST 'localhost:4599/set?gps_lat=51.5&gps_lon=-0.12'
                                                             carry the GPS to London; DE follows
    curl -X POST 'localhost:4599/set?gps_offset=3600'        GPS time an hour ahead of the computer
    curl -X POST 'localhost:4599/set?vfo=1'                  answer as rigctld started with --vfo;
                                                             HamClock sees it when it next connects
    curl -X POST 'localhost:4599/set?clear=1'                forget the recent commands (clear=rig,flrig:
                                                             only those stand-ins')

  Watch it change (macOS: brew install watch):
    watch -n1 "curl -s localhost:4599/rig"

MORE WAYS TO RUN IT

    python3 standins.py --rig 4540
        rigctld on another port. Set that port in Setup: the browser build's devserver.py refuses it
        until you add localhost:4540 in the launcher's HamClock > Local Devices, and the launcher's
        output says so. Shows the refusal and the fix.

    python3 standins.py --bind 0.0.0.0
        reachable from other computers, like a radio on a Raspberry Pi in the shack: in Setup on the
        computer running HamClock, use this computer's address, e.g. 192.168.1.20.

    python3 standins.py --log standins.jsonl
        also write each command, with the time, as a line of JSON, polls included:
        tail -f standins.jsonl

    python3 standins.py --no-flrig --no-gpsd
        only some of them, for example when the real flrig is already running on 12345.

    python3 standins.py --gps 41.26,-95.94
        start the GPS somewhere else than Chicago, such as where DE already is, so HamClock's DE
        doesn't move when it follows gpsd.

CHECKING IT ALL AT ONCE

    python3 standins_check.py
        starts these stand-ins and checks each of HamClock's links through its RESTful API, putting
        your panes back afterwards; see the top of that file for what to set in Setup.
"""
import argparse, json, re, socketserver, sys, threading, time, urllib.parse
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

POLLS = ('+\\get_ptt', 'rig.get_ptt', '+\\get_pos')

lock = threading.Lock()
state = {
    'rig': {'freq': 7000000, 'mode': 'LSB', 'ptt': 0, 'vfo_opt': False, 'connections': 0, 'cmds': []},
    'flrig': {'freq': 7000000, 'mode': 'LSB', 'ptt': 0, 'split': None, 'connections': 0, 'cmds': []},
    'rot': {'az': 90.0, 'el': 0.0, 'target': None, 'connections': 0, 'cmds': []},
    'gpsd': {'lat': 41.8781, 'lon': -87.6298, 'offset': 0, 'connections': 0, 'cmds': []},
}
args = logf = None


def log(dev, what):
    with lock:
        state[dev]['cmds'].append(what)
        del state[dev]['cmds'][:-100]
        if logf:
            logf.write(json.dumps({'t': round(time.time(), 3), 'dev': dev, 'cmd': what}) + '\n')
            logf.flush()
    if args.show_polls or not what.startswith(POLLS):
        print(f'{time.strftime("%H:%M:%S")} {dev:5} < {what}', flush=True)


class Lines(socketserver.StreamRequestHandler):
    def lines(self):
        for raw in self.rfile:
            yield raw.decode('latin-1').rstrip('\r\n')

    def send(self, text):
        self.wfile.write(text.encode('latin-1'))
        self.wfile.flush()

    def connected(self, dev):
        with lock:
            state[dev]['connections'] += 1
        print(f'{time.strftime("%H:%M:%S")} {dev:5} connection from {self.client_address[0]}', flush=True)


class Rigctld(Lines):
    """hamlib rigctld, extended response protocol (commands starting +\\)"""
    def handle(self):
        r = state['rig']
        self.connected('rig')
        for line in self.lines():
            if not line:
                continue
            log('rig', line)
            m = re.match(r'\+\\(\w+)\s*(.*)', line)
            if not m:
                self.send('RPRT -1\n')
                continue
            cmd, rest = m.group(1), m.group(2).split()
            if r['vfo_opt'] and cmd not in ('chk_vfo', 'set_vfo') and rest[:1] == ['currVFO']:
                rest = rest[1:]
            if cmd == 'chk_vfo':
                self.send(f"ChkVFO: {int(r['vfo_opt'])}\n")          # no RPRT, as real rigctld
            elif cmd == 'set_freq' and rest:
                r['freq'] = int(float(rest[0]))
                self.send(f"set_freq: {' '.join(rest)}\nRPRT 0\n")
            elif cmd == 'get_freq':
                self.send(f"get_freq:\nFrequency: {r['freq']}\nRPRT 0\n")
            elif cmd == 'set_mode' and rest:
                if rest[0] in ('USB', 'LSB', 'CW', 'CWR', 'AM', 'FM', 'RTTY', 'PKTUSB', 'PKTLSB', 'PKTFM'):
                    r['mode'] = rest[0]
                    self.send(f"set_mode: {' '.join(rest)}\nRPRT 0\n")
                else:
                    self.send(f"set_mode: {' '.join(rest)}\nRPRT -1\n")
            elif cmd == 'get_ptt':
                self.send(f"get_ptt:\nPTT: {r['ptt']}\nRPRT 0\n")
            elif cmd in ('set_split_vfo', 'set_vfo', 'set_func', 'set_rit', 'set_xit'):
                self.send(f"{cmd}: {' '.join(rest)}\nRPRT 0\n")
            else:
                self.send(f"{cmd}:\nRPRT -4\n")                      # not implemented


class Rotctld(Lines):
    """hamlib rotctld: a dummy rotator that turns 10 degrees a second toward its target"""
    def handle(self):
        r = state['rot']
        self.connected('rot')
        for line in self.lines():
            if not line:
                continue
            log('rot', line)
            m = re.match(r'\+\\(\w+)\s*(.*)', line)
            cmd, rest = (m.group(1), m.group(2).split()) if m else ('', [])
            if cmd == 'get_info':
                self.send('get_info:\nInfo: Dummy rotator\nRPRT 0\n')
            elif cmd == 'get_pos':
                self.send(f"get_pos:\nAzimuth: {r['az']:.2f}\nElevation: {r['el']:.2f}\nRPRT 0\n")
            elif cmd == 'dump_caps':
                self.send('dump_caps:\nCaps dump for model: 1\nModel name:\t\tDummy\nMfg name:\t\tHamlib\n'
                          'Min Azimuth:\t\t0.00\nMax Azimuth:\t\t360.00\nMin Elevation:\t\t0.00\n'
                          'Max Elevation:\t\t90.00\nRPRT 0\n')
            elif cmd == 'set_pos' and len(rest) >= 2:
                r['target'] = (float(rest[0]), float(rest[1]))
                self.send(f"set_pos: {rest[0]} {rest[1]}\nRPRT 0\n")
            elif cmd == 'stop':
                r['target'] = None
                self.send('stop:\nRPRT 0\n')
            else:
                self.send(f'{cmd}:\nRPRT -4\n')


def turn():
    while True:
        time.sleep(0.25)
        with lock:
            r = state['rot']
            if r['target']:
                for k, t in (('az', r['target'][0]), ('el', r['target'][1])):
                    r[k] += max(-2.5, min(2.5, t - r[k]))
                if (r['az'], r['el']) == r['target']:
                    r['target'] = None


class Flrig(BaseHTTPRequestHandler):
    """flrig's XML-RPC server (XmlRpc++: HTTP/1.1, the connection kept open)"""
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def setup(self):
        super().setup()
        with lock:
            state['flrig']['connections'] += 1
        print(f'{time.strftime("%H:%M:%S")} flrig connection from {self.client_address[0]}', flush=True)

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get('Content-Length') or 0)).decode()
        method = re.search(r'<methodName>\s*([\w.]+)', body)
        method = method.group(1) if method else '?'
        val = re.search(r'<value>\s*<(\w+)>([^<]*)</\1>', body)
        vtype, value = (val.group(1), val.group(2)) if val else ('', '')
        log('flrig', f'{method}({value}:{vtype})' if val else method)
        f = state['flrig']
        result = ''
        if method == 'rig.set_vfoA':
            f['freq'] = int(float(value))
        elif method == 'rig.get_vfoA':
            result = str(f['freq'])                     # flrig answers with a string
        elif method == 'rig.set_mode':
            f['mode'] = value
        elif method == 'rig.set_split':
            f['split'] = value
        elif method == 'rig.get_ptt':
            result = f'<i4>{f["ptt"]}</i4>'
        out = ('<?xml version="1.0"?>\r\n<methodResponse><params><param>\r\n'
               f'\t<value>{result}</value>\r\n</param></params></methodResponse>\r\n').encode()
        self.send_response(200)
        self.send_header('Server', 'XMLRPC++ 0.8')
        self.send_header('Content-Type', 'text/xml')
        self.send_header('Content-length', str(len(out)))
        self.end_headers()
        self.wfile.write(out)


class Gpsd(Lines):
    """gpsd's JSON protocol: VERSION on connect; after ?WATCH and ?POLL, a POLL then a TPV a second"""
    def handle(self):
        g = state['gpsd']
        self.connected('gpsd')
        self.send('{"class":"VERSION","release":"3.25","rev":"3.25","proto_major":3,"proto_minor":15}\n')
        stop = threading.Event()

        def tpv():
            t = datetime.fromtimestamp(time.time() + g['offset'], timezone.utc)
            return ('{"class":"TPV","device":"/dev/ttyACM0","status":2,"mode":3,'
                    f'"time":"{t.strftime("%Y-%m-%dT%H:%M:%S")}.000Z","ept":0.005,'
                    f'"lat":{g["lat"]:.9f},"lon":{g["lon"]:.9f},"altHAE":200.0,"speed":0.0}}')

        def stream():
            while not stop.wait(1.0):
                try:
                    self.send(tpv() + '\n')
                except OSError:
                    return
        for line in self.lines():
            log('gpsd', line)
            if '?WATCH' in line:
                self.send('{"class":"DEVICES","devices":[{"class":"DEVICE","path":"/dev/ttyACM0",'
                          '"driver":"u-blox","activated":"2026-12-23T00:00:00.000Z"}]}\n'
                          '{"class":"WATCH","enable":true,"json":true}\n')
                threading.Thread(target=stream, daemon=True).start()
            if '?POLL' in line:
                now = datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%S.000Z')
                self.send(f'{{"class":"POLL","time":"{now}","active":1,"tpv":[{tpv()}],"sky":[]}}\n')
        stop.set()


SETTABLE = {
    'ptt': 'key (1) or unkey (0) the radio, rigctld and flrig both',
    'freq': 'the radio\'s frequency in Hz, rigctld and flrig both',
    'mode': 'the radio\'s mode, such as USB, LSB, CW, FM or PKTUSB',
    'rot_az': 'rotator azimuth, degrees', 'rot_el': 'rotator elevation, degrees',
    'gps_lat': 'GPS latitude, degrees north', 'gps_lon': 'GPS longitude, degrees east',
    'gps_offset': 'GPS time minus the computer\'s, seconds',
    'vfo': '1 to answer as rigctld --vfo, 0 not',
    'clear': "1 to forget all the recent commands, or some stand-ins' as rig,flrig,rot,gpsd",
}


class Control(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def reply(self, obj, code=200):
        out = (json.dumps(obj, indent=1) + '\n').encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    def do_GET(self):
        dev = self.path.strip('/').split('?')[0]
        with lock:
            if not dev:
                self.reply(state)
            elif dev in state:
                self.reply(state[dev])
            else:
                self.reply({'error': f'no {dev!r}: try /, /rig, /flrig, /rot or /gpsd'}, 404)

    def do_POST(self):
        q = dict(urllib.parse.parse_qsl(self.path.partition('?')[2]))
        unknown = [k for k in q if k not in SETTABLE]
        if self.path.split('?')[0] != '/set' or unknown or not q:
            self.reply({'error': f'unknown: {", ".join(unknown)}' if unknown else 'POST /set?name=value',
                        'can set': SETTABLE}, 400)
            return
        v, bad = {}, []                         # check every value before changing anything
        for k in q:
            try:
                if k == 'clear':
                    v[k] = list(state) if q[k] in ('1', 'all') else q[k].split(',')
                    if not set(v[k]) <= set(state):
                        raise ValueError
                else:
                    v[k] = (q[k].upper() if k == 'mode' else int(float(q[k])) if k in ('ptt', 'freq', 'vfo')
                            else float(q[k]))
            except ValueError:
                bad.append(f'{k}={q[k]}')
        if bad:
            self.reply({'error': 'not understood: ' + ', '.join(bad), 'can set': SETTABLE}, 400)
            return
        with lock:
            for k, dev, sk in (('ptt', 'rig', 'ptt'), ('ptt', 'flrig', 'ptt'), ('freq', 'rig', 'freq'),
                               ('freq', 'flrig', 'freq'), ('mode', 'rig', 'mode'), ('mode', 'flrig', 'mode'),
                               ('rot_az', 'rot', 'az'), ('rot_el', 'rot', 'el'), ('gps_lat', 'gpsd', 'lat'),
                               ('gps_lon', 'gpsd', 'lon'), ('gps_offset', 'gpsd', 'offset')):
                if k in v:
                    state[dev][sk] = v[k]
            if 'rot_az' in v or 'rot_el' in v:
                state['rot']['target'] = None           # moved by hand: stop going where HamClock said
            if 'vfo' in v:
                state['rig']['vfo_opt'] = v['vfo'] == 1
            for d in v.get('clear', []):
                state[d]['cmds'] = []
        print(f'{time.strftime("%H:%M:%S")} set   {q}', flush=True)
        self.reply({'ok': True, 'set': q})


class TS(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


class HS(ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True


def main():
    global args, logf
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--bind', default='127.0.0.1',
                    help='address to listen on (default 127.0.0.1; 0.0.0.0 for other computers too)')
    ap.add_argument('--rig', type=int, default=4532, metavar='PORT', help='rigctld port (default 4532)')
    ap.add_argument('--rot', type=int, default=4533, metavar='PORT', help='rotctld port (default 4533)')
    ap.add_argument('--flrig', type=int, default=12345, metavar='PORT', help='flrig port (default 12345)')
    ap.add_argument('--gpsd', type=int, default=2947, metavar='PORT', help='gpsd port (default 2947)')
    ap.add_argument('--control', type=int, default=4599, metavar='PORT', help='control port (default 4599)')
    for opt, name in (('rig', 'rigctld'), ('rot', 'rotctld'), ('flrig', 'flrig'), ('gpsd', 'gpsd')):
        ap.add_argument(f'--no-{opt}', action='store_true', help=f'leave out the {name} stand-in')
    ap.add_argument('--gps', metavar='LAT,LON', help='where the GPS starts (default 41.8781,-87.6298, Chicago)')
    ap.add_argument('--show-polls', action='store_true', help="also print HamClock's PTT and position polls")
    ap.add_argument('--log', metavar='FILE', help='append each command to FILE as a line of JSON')
    args = ap.parse_args()
    logf = open(args.log, 'a') if args.log else None
    if args.gps:
        try:
            lat, lon = (float(v) for v in args.gps.split(','))
        except ValueError:
            sys.exit('--gps wants LAT,LON in degrees, such as 41.26,-95.94')
        state['gpsd']['lat'], state['gpsd']['lon'] = lat, lon

    want = [('rigctld', 'rig', args.rig, TS, Rigctld, args.no_rig),
            ('rotctld', 'rot', args.rot, TS, Rotctld, args.no_rot),
            ('flrig', 'flrig', args.flrig, HS, Flrig, args.no_flrig),
            ('gpsd', 'gpsd', args.gpsd, TS, Gpsd, args.no_gpsd),
            ('control', 'control', args.control, HS, Control, False)]
    started = []
    for name, opt, port, cls, handler, skip in want:
        if skip:
            continue
        try:
            srv = cls((args.bind, port), handler)
        except OSError as e:
            sys.exit(f'{name}: port {port} on {args.bind}: {e.strerror}; is the real {name} running? '
                     f'(--no-{opt} leaves it out, --{opt} PORT picks another)' if name != 'control'
                     else f'control: port {port}: {e.strerror} (--control PORT picks another)')
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        started.append(f'{name} {port}')
    threading.Thread(target=turn, daemon=True).start()
    print(f'stand-ins on {args.bind}: ' + ', '.join(started), flush=True)
    print(f'try: curl localhost:{args.control}    (python3 standins.py --help for more)', flush=True)
    try:
        while True:
            time.sleep(3600)
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
