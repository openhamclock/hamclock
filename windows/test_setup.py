"""Check an installer made by build.sh, on Windows:

    python windows\\test_setup.py windows\\dist\\HamClock-Setup.exe

Installs it, runs HamClock at every size, checks its links to other programs with stand-ins for them, starts and quits
HamClock.exe, installs again over a running copy, then uninstalls. Needs no outside servers. Won't run if HamClock is
already on this PC, because it would remove it."""

import os, re, shutil, socket, subprocess, sys, time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STANDINS = os.path.join(REPO, 'wasm', 'test')                       # its tests work with any HamClock
sys.dont_write_bytecode = True                                      # leave those folders as they are
sys.path[:0] = STANDINS, os.path.join(REPO, 'ESPHamClock', 'test')
from hamclock_targets import Backend, eeprom_text, wait_ready       # noqa: E402
from hctest import HamClock, HCError                                # noqa: E402
from udpspots import wsjtx_status                                   # noqa: E402

SETUP = os.path.abspath(sys.argv[1])
APP = os.path.join(os.environ['LOCALAPPDATA'], 'Programs', 'HamClock')
DATA = os.path.join(os.environ['LOCALAPPDATA'], 'HamClock')         # settings and logs
BIN = os.path.join(APP, 'engine', 'usr', 'bin')
EXE = os.path.join(APP, 'HamClock.exe')
ENV = dict(os.environ, PATH=BIN + ';' + os.path.join(os.environ['SystemRoot'], 'System32'))     # as HamClock.exe does
SIZES = (800, 480), (1600, 960), (2400, 1440), (3200, 1920)
started = []                                                        # to stop if something goes wrong


def run(*cmd):
    subprocess.run(cmd, check=True, timeout=300)


def start(*cmd, **how):
    started.append(subprocess.Popen(cmd, **how))
    return started[-1]


def wait_for(what, check, timeout=60):
    end = time.time() + timeout
    while not check():
        assert time.time() < end, 'waited %d s for %s' % (timeout, what)
        time.sleep(0.5)


def read(path):
    """Return the text of a file, empty if it isn't there yet"""
    try:
        with open(path, errors='replace') as f:
            return f.read()
    except FileNotFoundError:
        return ''


def live(port):
    """Whether HamClock's Live Web page answers"""
    try:
        return b'HamClock' in HamClock('http://127.0.0.1:%d' % port, timeout=10).get('/live.html', tries=1)
    except HCError:
        return False


def run_engine(w, h, name, backend, **settings):
    """Start HamClock itself, without HamClock.exe. It has a call and a place already, so it doesn't open its Setup
    page, and it gets the time from this PC. Return its process, its RESTful API and where its log is"""
    folder = os.path.join(DATA, name)
    os.makedirs(folder)
    with open(os.path.join(folder, 'eeprom'), 'w', newline='\n') as f:
        f.write(eeprom_text({'NV_NTPSET': 2, **settings}))
    unix = '/' + folder[0].lower() + folder[2:].replace('\\', '/')
    with open(os.path.join(folder, 'output.txt'), 'w') as out:
        engine = start(os.path.join(BIN, 'hamclock-web-%dx%d.exe' % (w, h)), '-k', '-b', backend, '-d', unix,
                       '-e', '18080', '-w', '18081', '-r', '18082',
                       env=ENV, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
    log = os.path.join(folder, 'diagnostic-log.txt')
    wait_for('HamClock', lambda: 'Starting Arduino loop()' in read(log), 120)
    return engine, HamClock('http://127.0.0.1:18080'), log


def stop_engine(engine, hc):
    try:
        hc.get('/exit', tries=1)
    except HCError:
        pass                                                # gone before its answer got here
    engine.wait(20)


def test_links(backend):
    """HamClock's links to other programs, using stand-ins for rigctld, flrig, rotctld and gpsd"""
    standins = start(sys.executable, os.path.join(STANDINS, 'standins.py'), '--gps', '47.6,-122.3',
                     stdout=subprocess.DEVNULL)
    time.sleep(2)
    engine, hc, log = run_engine(800, 480, 'test-links', backend, NV_SETRADIO=1,
                                 NV_RIGUSE=1, NV_RIGHOST='localhost', NV_RIGPORT=4532,
                                 NV_FLRIGUSE=1, NV_FLRIGHOST='localhost', NV_FLRIGPORT=12345,
                                 NV_ROTUSE=1, NV_ROTHOST='localhost', NV_ROTPORT=4533,
                                 NV_USEGPSD=3, NV_GPSDHOST='localhost',
                                 NV_USEDXCLUSTER=1, NV_WSJT_DX=1, NV_DXHOST='224.0.0.1', NV_DXPORT=2237)
    wait_ready(hc)
    assert re.search(r'^DE_lat +47\.60 ', hc.text('/get_de.txt'), re.M), 'DE did not follow gpsd'
    run(sys.executable, os.path.join(STANDINS, 'standins_check.py'), '--rest', hc.base, '--gps-wait', '1')
    standins.kill()

    # WSJT-X, sharing its port with other programs, sends to the loopback interface unless told otherwise
    def spotted():
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton('127.0.0.1'))
            try:
                s.sendto(wsjtx_status('JA1ABC', 'PM95', 'W1AW', 'FN31pr', 14074000), ('224.0.0.1', 2237))
            except OSError as e:                            # Windows can refuse until HamClock is listening
                print('WSJT-X stand-in:', e)
        time.sleep(2)
        return 'JA1ABC' in hc.text('/get_dxspots.txt')
    hc.set_pane(1, 'DX_Cluster')
    wait_for('a spot from WSJT-X', spotted, 30)

    # satellite alerts come from hams.at with curl. it doesn't matter here whether it answers, only that curl ran
    hc.set_pane(2, 'Sat_Alerts')
    wait_for('curl', lambda: 'HAMSAT: curl' in read(log), 30)
    assert hc.alive() and 'HAMSAT: connect failed' not in read(log), 'could not run curl'
    stop_engine(engine, hc)


def test(backend, version):
    print('install')
    run(SETUP, '/S')

    # some panes run curl, which comes with Windows, by way of the sh that comes with HamClock
    curl = subprocess.run([os.path.join(BIN, 'sh.exe'), '-c', 'exec /bin/sh -c "curl --version"'], env=ENV,
                          stdout=subprocess.PIPE, text=True, timeout=60).stdout
    assert curl.startswith('curl '), 'sh can not run curl: ' + curl

    for w, h in SIZES:
        print('run at %dx%d' % (w, h))
        engine, hc, _ = run_engine(w, h, 'test-%d' % w, backend)
        assert re.search(r'^Version +%s\s*$' % re.escape(version), hc.text('/get_sys.txt'), re.M)
        screen = hc.capture()
        assert (screen.w, screen.h) == (w, h), 'its screen is %dx%d' % (screen.w, screen.h)
        assert live(18081)
        stop_engine(engine, hc)

    print('rig, rotator, GPS, WSJT-X and curl')
    test_links(backend)

    print('start HamClock.exe, start it again, quit')
    with open(os.path.join(DATA, 'HamClock.ini'), 'w') as ini:
        ini.write('[HamClock]\nBackend=%s\nKeepRunning=1\n' % backend)      # in case Edge can't run here
    first = start(EXE)
    wait_for('Live Web', lambda: live(8081))
    run(EXE)                                                # just asks the first to show its window
    assert first.poll() is None and live(8081)
    run(EXE, '--quit')
    assert first.wait(20) == 0 and not live(8081)

    print('install over a running copy')
    first = start(EXE)
    wait_for('Live Web', lambda: live(8081))
    run(SETUP, '/S')
    assert first.wait(20) == 0 and not live(8081)

    print('uninstall')
    run(os.path.join(APP, 'uninstall.exe'), '/S')           # returns early, a copy of it does the work
    wait_for('uninstall', lambda: not os.path.exists(APP))
    assert os.path.exists(os.path.join(DATA, 'HamClock.ini')), 'settings were not kept'


for path in APP, DATA:
    if os.path.exists(path):
        sys.exit('HamClock is already on this PC: %s exists' % path)
version = re.search(r'hc_version = "(.*?)"', read(os.path.join(REPO, 'ESPHamClock', 'version.cpp'))).group(1)
try:
    test('127.0.0.1:%d' % Backend().port, version)
except BaseException:
    for program in started:
        program.kill()
    for top, _, files in os.walk(DATA):                     # show what HamClock had to say
        for name in files:
            if name.endswith(('log.txt', 'output.txt')):
                print('=== %s\n%s' % (os.path.join(top, name), read(os.path.join(top, name))[-5000:]))
    print('FAILED, see below. HamClock is still installed if you want to look into it: uninstall it to test again')
    raise
shutil.rmtree(DATA, ignore_errors=True)                     # Edge might not have let go of its part yet
print('ok')
