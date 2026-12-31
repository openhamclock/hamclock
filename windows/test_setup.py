"""Check an installer made by build_msi.ps1, on Windows:

    python windows\\test_setup.py windows\\dist\\HamClock-Setup.msi [another build of it, to update to]

Installs it, runs HamClock at every size, checks its links to other programs with stand-ins for them, starts and quits
HamClock.exe, installs again over a running copy, then uninstalls. Needs no outside servers. Won't run if HamClock is
already on this PC, because it would remove it."""

import ctypes, os, re, shutil, socket, struct, subprocess, sys, time, winreg

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STANDINS = os.path.join(REPO, 'wasm', 'test')                       # its tests work with any HamClock
sys.dont_write_bytecode = True                                      # leave those folders as they are
sys.path[:0] = STANDINS, os.path.join(REPO, 'ESPHamClock', 'test')
from hamclock_targets import Backend, eeprom_text, wait_ready       # noqa: E402
from hctest import HamClock, HCError                                # noqa: E402
from udpspots import wsjtx_status                                   # noqa: E402

SETUP = os.path.abspath(sys.argv[1])
UPDATE = os.path.abspath(sys.argv[-1])
APP = os.path.join(os.environ['LOCALAPPDATA'], 'Programs', 'HamClock')
DATA = os.path.join(os.environ['LOCALAPPDATA'], 'HamClock')         # settings and logs
BIN = os.path.join(APP, 'engine', 'usr', 'bin')
EXE = os.path.join(APP, 'HamClock.exe')
ENV = dict(os.environ, PATH=BIN + ';' + os.path.join(os.environ['SystemRoot'], 'System32'))     # as HamClock.exe does
ICON = os.path.join(os.environ['USERPROFILE'], 'Desktop', 'HamClock.lnk')
SIZES = (800, 480), (1600, 960), (2400, 1440), (3200, 1920)
RUN_KEY = r'Software\Microsoft\Windows\CurrentVersion\Run'          # what starts at sign-in
OLD_KEY = r'Software\Microsoft\Windows\CurrentVersion\Uninstall\HamClock'  # from HamClock-Setup.exe, up to 4.35b03
started = []                                                        # to stop if something goes wrong


def run(*cmd):
    subprocess.run(cmd, check=True, timeout=300)


def msi(what, path):
    run('msiexec', what, path, '/qn', '/l*v', 'msi%s.log' % what.replace('/', '-'))


def reg_value(key, name):
    """A registry value of this user, None if it isn't there"""
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as k:
            return winreg.QueryValueEx(k, name)[0]
    except FileNotFoundError:
        return None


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


def run_engine(w, h, name, backend, setup=False, **settings):
    """Start HamClock itself, without HamClock.exe. It has a call and a place already, so it only opens its Setup
    page if asked to, and it gets the time from this PC. Return its process, its RESTful API and where its log is"""
    folder = os.path.join(DATA, name)
    os.makedirs(folder)
    with open(os.path.join(folder, 'eeprom'), 'w', newline='\n') as f:
        settings = {'NV_NTPSET': 2, **settings}
        f.write(eeprom_text({k: v for k, v in settings.items() if v is not None}))
    unix = '/' + folder[0].lower() + folder[2:].replace('\\', '/')
    with open(os.path.join(folder, 'output.txt'), 'w') as out:
        engine = start(os.path.join(BIN, 'hamclock-web-%dx%d.exe' % (w, h)), '-u' if setup else '-k', '-b', backend, '-d', unix,
                       '-e', '18080', '-w', '18081', '-r', '18082',
                       env=ENV, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
    log = os.path.join(folder, 'diagnostic-log.txt')
    wait_for('HamClock', lambda: ('Setup: running' if setup else 'Starting Arduino loop()') in read(log), 120)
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


def live_tap(*taps):
    """Tap these places on Live Web, as its page does. Setup doesn't take taps from the RESTful API"""
    with socket.create_connection(('127.0.0.1', 18081), 10) as s:
        s.sendall(b'GET / HTTP/1.1\r\nHost: 127.0.0.1:18081\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
                  b'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n')
        assert b' 101 ' in s.recv(1000)
        for x, y in taps:
            msg = b'set_touch?x=%d&y=%d&button=0' % (x, y)
            s.sendall(struct.pack('BB4x', 0x81, 0x80 | len(msg)) + msg)     # masked with 0
            time.sleep(1)


def test_picker(backend):
    """Choose an ADIF log in Setup with the Windows Open dialog"""
    log_path = os.path.join(DATA, 'a folder with quite a long name', 'My station log.adi')
    os.makedirs(os.path.dirname(log_path))
    with open(log_path, 'w') as f:
        f.write('<EOH>\n<CALL:6>JA1ABC <QSO_DATE:8>20260101 <TIME_ON:4>0000 <BAND:3>20m <FREQ:6>14.074 <MODE:3>FT8 '
                '<GRIDSQUARE:4>PM95 <EOR>\n')
    engine, hc, log = run_engine(800, 480, 'test-picker', backend, setup=True, NV_NTPSET=None,
                                 NV_HAMALERT_PASSWD='not-for-the-log-1', NV_HAMSATKEY='not-for-the-log-2')
    live_tap((770, 17), (770, 17), (130, 148))              # next page twice, then ADIF? Yes

    user32 = ctypes.WinDLL('user32')
    user32.FindWindowW.restype = user32.GetDlgItem.restype = ctypes.c_void_p
    user32.GetDlgItem.argtypes = ctypes.c_void_p, ctypes.c_int
    user32.SendMessageW.argtypes = ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_wchar_p
    user32.PostMessageW.argtypes = ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t

    def dialog():
        return user32.FindWindowW('#32770', 'Choose your ADIF log')

    def name_box():
        dlg = dialog()
        return dlg and user32.GetDlgItem(dlg, 0x47c)
    wait_for('the Open dialog', name_box, 30)
    time.sleep(2)
    dlg = dialog()
    box = user32.GetDlgItem(dlg, 0x47c)
    assert box and user32.SendMessageW(box, 0x0c, 0, log_path), 'could not set the file name'  # WM_SETTEXT
    user32.PostMessageW(dlg, 0x111, 1, 0)                                                      # WM_COMMAND IDOK
    wait_for('the Open dialog to close', lambda: not dialog(), 30)
    wait_for('the picked log', lambda: 'ADIF: picked' in read(log), 30)

    live_tap((735, 418))                                    # Done
    wait_for('HamClock', lambda: 'Starting Arduino loop()' in read(log), 120)
    assert re.search(r'file: = @PC:My_station_log\.adi\s', read(log)), 'Setup did not get the log'
    assert re.search(r'NTP\? = Computer\s', read(log)), 'the time is not from this PC by default'
    assert '#define NO_POST_DIAGS' in read(log), 'HamClock could send its log and settings to the data server'
    assert 'not-for-the-log' not in read(log), 'a password or key is in the log'
    assert 'COMPUTERNAME=' not in read(log) and 'HOME=' in read(log), 'the log has all of the environment'
    wait_ready(hc)
    hc.set_pane(1, 'ADIF')
    wait_for('the log', lambda: re.search(r'^ADIF_qsos +1\s', hc.text('/get_adif.txt'), re.M), 30)
    stop_engine(engine, hc)


def view_pid():
    """The browser that has HamClock's window, 0 if none. It names a hidden window after the profile"""
    user32 = ctypes.WinDLL('user32')
    user32.FindWindowExW.restype = ctypes.c_void_p
    user32.FindWindowExW.argtypes = ctypes.c_void_p, ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_wchar_p
    window = user32.FindWindowExW(-3, None, 'Chrome_MessageWindow', os.path.join(DATA, 'window'))
    pid = ctypes.c_ulong()
    user32.GetWindowThreadProcessId(ctypes.c_void_p(window), ctypes.byref(pid))
    return pid.value


def view_windows():
    """HamClock's windows, there should be just one"""
    user32, pid, found = ctypes.WinDLL('user32'), view_pid(), []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def each(window, _):
        owner, title = ctypes.c_ulong(), ctypes.create_unicode_buffer(100)
        user32.GetWindowThreadProcessId(ctypes.c_void_p(window), ctypes.byref(owner))
        user32.GetWindowTextW(ctypes.c_void_p(window), title, 100)
        if owner.value == pid and title.value == 'HamClock for Windows':
            found.append(window)
        return True
    user32.EnumWindows(each, None)
    return found


def close_view():
    """Close HamClock's window as its X does. Return how many there were"""
    found = view_windows()
    for window in found:
        ctypes.WinDLL('user32').PostMessageW(ctypes.c_void_p(window), 0x10, 0, 0)       # WM_CLOSE
    return len(found)


def picture(icon):
    """The pixels of a Windows icon, None if there isn't one"""
    class IconInfo(ctypes.Structure):
        _fields_ = [('is_icon', ctypes.c_int), ('x', ctypes.c_ulong), ('y', ctypes.c_ulong),
                    ('mask', ctypes.c_void_p), ('color', ctypes.c_void_p)]
    info, bits = IconInfo(), ctypes.create_string_buffer(256 * 256 * 4)
    if not icon or not ctypes.WinDLL('user32').GetIconInfo(ctypes.c_void_p(icon), ctypes.byref(info)):
        return None
    size = ctypes.WinDLL('gdi32').GetBitmapBits(ctypes.c_void_p(info.color), len(bits), bits)
    return bits.raw[:size]


def has_our_icon():
    """Whether HamClock's window has the large icon in HamClock.exe, which the taskbar uses, not one Edge made from
    the page's 16x16 icon"""
    user32, ours = ctypes.WinDLL('user32'), ctypes.c_void_p()
    user32.SendMessageW.restype = ctypes.c_void_p
    ctypes.WinDLL('shell32').ExtractIconExW(EXE, 0, ctypes.byref(ours), None, 1)
    assert picture(ours.value), 'HamClock.exe has no icon'
    return [picture(user32.SendMessageW(ctypes.c_void_p(window), 0x7f, 1, None))        # WM_GETICON, ICON_BIG
            for window in view_windows()] == [picture(ours.value)]


def test_window(backend):
    """HamClock.exe finds its window even in a browser it did not start itself, as Edge sometimes arranges"""
    with open(os.path.join(DATA, 'HamClock.ini'), 'w') as ini:
        ini.write('[HamClock]\nBackend=%s\n' % backend)
    edge = os.path.join(os.environ['ProgramFiles(x86)'], 'Microsoft', 'Edge', 'Application', 'msedge.exe')
    start(edge, '--app=about:blank', '--user-data-dir=' + os.path.join(DATA, 'window'), '--no-first-run')
    wait_for('Edge', view_pid)
    old = view_pid()
    first = start(EXE)
    wait_for('Live Web', lambda: live(8081))
    wait_for('a new window', lambda: view_pid() not in (0, old))
    time.sleep(10)
    assert first.poll() is None
    assert b'hamclock-web.exe' in subprocess.check_output(['tasklist', '/fi', 'imagename eq hamclock-web.exe'])
    wait_for('its own icon on the window', has_our_icon, 20)
    assert close_view() == 1, 'not just one window'
    assert first.wait(20) == 0 and not live(8081), 'still running after its window closed'


def test(backend, version):
    print('install, where HamClock-Setup.exe did before')
    os.makedirs(APP)
    for name in 'uninstall.exe', 'README.txt':
        with open(os.path.join(APP, name), 'w') as f:
            f.write('old')
    winreg.SetValue(winreg.HKEY_CURRENT_USER, OLD_KEY, winreg.REG_SZ, 'old')
    msi('/i', SETUP)
    assert os.path.exists(ICON)
    assert not os.path.exists(os.path.join(APP, 'uninstall.exe')), 'the old uninstaller is still there'
    assert reg_value(OLD_KEY, '') is None, 'the old one is still in Installed apps'
    assert version in read(os.path.join(APP, 'README.txt')), 'an old file was not replaced'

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

    print('choose an ADIF log in Setup')
    test_picker(backend)

    print('one window, and closing it stops HamClock')
    test_window(backend)

    print('start HamClock.exe, start it again, quit')
    with open(os.path.join(DATA, 'HamClock.ini'), 'w') as ini:
        ini.write('[HamClock]\nBackend=%s\nKeepRunning=1\n' % backend)      # in case Edge can't run here
    first = start(EXE)
    wait_for('Live Web', lambda: live(8081))
    run(EXE)                                                # just asks the first to show its window
    assert first.poll() is None and live(8081)
    run(EXE, '--quit')
    assert first.wait(20) == 0 and not live(8081)

    print('update a running copy that starts at sign-in')
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, RUN_KEY) as k:
        winreg.SetValueEx(k, 'HamClock', 0, winreg.REG_SZ, '"%s"' % EXE)
    first = start(EXE)
    wait_for('Live Web', lambda: live(8081))
    msi('/i', UPDATE)
    assert first.wait(20) == 0 and not live(8081)
    assert os.path.exists(EXE) and reg_value(RUN_KEY, 'HamClock'), 'updating lost the program or starting at sign-in'

    print('uninstall')
    msi('/x', UPDATE)
    assert not os.path.exists(APP), 'something was left in ' + APP
    assert not reg_value(RUN_KEY, 'HamClock'), 'it would still start at sign-in'
    assert not os.path.exists(ICON), 'the desktop icon is still there'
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
