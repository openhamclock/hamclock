"""Check an installer made by build.sh, on Windows:

    python windows\\test_setup.py windows\\dist\\HamClock-Setup.exe

Installs it, runs HamClock at every size, starts and quits HamClock.exe, installs again over a running copy, then
uninstalls. Uses no outside servers. Won't run if HamClock is already on this PC, because it would remove it."""

import os, re, shutil, subprocess, sys, time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True                                      # leave ESPHamClock/test as it is
sys.path.insert(0, os.path.join(REPO, 'ESPHamClock', 'test'))
from hctest import Eeprom, HamClock, HCError, MockBackend           # noqa: E402

SETUP = os.path.abspath(sys.argv[1])
APP = os.path.join(os.environ['LOCALAPPDATA'], 'Programs', 'HamClock')
DATA = os.path.join(os.environ['LOCALAPPDATA'], 'HamClock')         # settings and logs
BIN = os.path.join(APP, 'engine', 'usr', 'bin')
EXE = os.path.join(APP, 'HamClock.exe')
SIZES = (800, 480), (1600, 960), (2400, 1440), (3200, 1920)
started = []                                                        # to stop if something goes wrong


def run(*cmd):
    subprocess.run(cmd, check=True, timeout=120)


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


def set_up(folder):
    """Make a folder for a HamClock that has a call and a place, so it doesn't start with its Setup page, and
    that gets the time from this PC instead of the internet"""
    os.makedirs(folder)
    ee = Eeprom(os.path.join(REPO, 'doc', 'eeprom', 'hceeprom.csv'))
    for name, value in {'NV_CALLSIGN': 'W1AW', 'NV_DE_LAT': 41.7, 'NV_DE_LNG': -72.7, 'NV_DE_GRID': 'FN31pr',
                        'NV_NTPSET': 2}.items():
        ee.set(name, value)
    with open(os.path.join(folder, 'eeprom'), 'w', newline='\n') as f:
        f.writelines('%08X %02X\n' % av for av in enumerate(ee.buf))


def test(backend, version):
    print('install')
    run(SETUP, '/S')

    # some panes run curl, which comes with Windows, by way of the sh that comes with HamClock
    env = dict(os.environ, PATH=BIN + ';' + os.path.join(os.environ['SystemRoot'], 'System32'))
    curl = subprocess.run([os.path.join(BIN, 'sh.exe'), '-c', 'exec /bin/sh -c "curl --version"'], env=env,
                          stdout=subprocess.PIPE, text=True, timeout=60).stdout
    assert curl.startswith('curl '), 'sh can not run curl: ' + curl

    for w, h in SIZES:
        print('run at %dx%d' % (w, h))
        folder = os.path.join(DATA, 'test-%d' % w)
        set_up(folder)
        unix = '/' + folder[0].lower() + folder[2:].replace('\\', '/')
        with open(os.path.join(folder, 'output.txt'), 'w') as out:
            engine = start(os.path.join(BIN, 'hamclock-web-%dx%d.exe' % (w, h)), '-k', '-b', backend, '-d', unix,
                           '-e', '18080', '-w', '18081', '-r', '18082',
                           env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
        log = os.path.join(folder, 'diagnostic-log.txt')
        wait_for('HamClock', lambda: 'Starting Arduino loop()' in read(log), 120)
        hc = HamClock('http://127.0.0.1:18080')
        assert re.search(r'^Version +%s\s*$' % re.escape(version), hc.text('/get_sys.txt'), re.M)
        screen = hc.capture()
        assert (screen.w, screen.h) == (w, h), 'its screen is %dx%d' % (screen.w, screen.h)
        assert live(18081)
        try:
            hc.get('/exit', tries=1)
        except HCError:
            pass                                            # gone before its answer got here
        engine.wait(20)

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
    test('127.0.0.1:%d' % MockBackend(hamclock_now=time.time()).port, version)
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
