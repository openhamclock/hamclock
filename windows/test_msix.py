"""Check the Microsoft Store package made by build_msix.ps1, on Windows, as an administrator:

    python windows\\test_msix.py windows\\dist\\HamClock-4.35.100.0.msix

Turns on Developer Mode, which an unsigned package needs, installs the package file with install_msix_test.ps1,
starts HamClock from the Start menu entry, checks that it runs from the package and keeps its settings there, that View
Log opens the log there, that Upload ADIF Log opens its page in the browser, that Settings shows the log as it grows
and that closing Settings leaves HamClock running, quits it and removes the package. Needs no outside servers. Run
test_setup.py first, or on a PC without HamClock: both use the same ports."""

import ctypes, os, subprocess, sys, time, xml.etree.ElementTree as ET

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path[:0] = os.path.join(REPO, 'wasm', 'test'), os.path.join(REPO, 'ESPHamClock', 'test')
from hamclock_targets import Backend                                # noqa: E402
from hctest import HamClock, HCError                                # noqa: E402

MSIX = os.path.abspath(sys.argv[1])
INSTALL = os.path.join(REPO, 'windows', 'install_msix_test.ps1')
FOLDER = os.path.join(os.environ['LOCALAPPDATA'], 'HamClock-msix-test')      # where install_msix_test.ps1 puts it


def ps(command):
    return subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command',
                           "$ErrorActionPreference='Stop'; " + command],
                          check=True, timeout=300, stdout=subprocess.PIPE, text=True).stdout.strip()


def wait_for(what, check, timeout=90):
    end = time.time() + timeout
    while not check():
        assert time.time() < end, 'waited %d s for %s' % (timeout, what)
        time.sleep(0.5)


def live():
    try:
        return b'HamClock' in HamClock('http://127.0.0.1:8081', timeout=10).get('/live.html', tries=1)
    except HCError:
        return False


def processes(image):
    """The paths of the programs running with this name. One that is just ending may still be listed, without a path"""
    command = "Get-Process -Name '%s' -ErrorAction Ignore | ForEach-Object { $_.Path }" % image
    return subprocess.run(['powershell', '-NoProfile', '-Command', command],
                          timeout=60, stdout=subprocess.PIPE, text=True).stdout.split('\n')[:-1]


def test(backend):
    ps("New-ItemProperty -Force -Path HKLM:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AppModelUnlock "
       "-Name AllowDevelopmentWithoutDevLicense -PropertyType DWord -Value 1 | Out-Null")
    print('install')
    ps("& '%s' -Msix '%s'" % (INSTALL, MSIX))
    name = ET.parse(os.path.join(FOLDER, 'AppxManifest.xml')).getroot().find(
        '{http://schemas.microsoft.com/appx/manifest/foundation/windows10}Identity').get('Name')
    family = ps("(Get-AppxPackage -Name '%s').PackageFamilyName" % name)
    assert family, 'not registered'
    # the package keeps what HamClock.exe writes to %LOCALAPPDATA% in a folder of its own
    local = os.path.join(os.environ['LOCALAPPDATA'], 'Packages', family, 'LocalCache', 'Local', 'HamClock')
    try:
        os.makedirs(local, exist_ok=True)
        with open(os.path.join(local, 'HamClock.ini'), 'w') as ini:
            ini.write('[HamClock]\nBackend=%s\nKeepRunning=1\n' % backend)      # in case Edge can't run here

        print('start from the Start menu entry')
        subprocess.run(['explorer.exe', 'shell:AppsFolder\\%s!HamClock' % family], timeout=60)
        wait_for('Live Web', live)
        launchers = [p for p in processes('HamClock') if os.path.normcase(p).startswith(os.path.normcase(FOLDER))]
        assert launchers, 'HamClock.exe is not running from the package: %s' % processes('HamClock')
        engines = processes('hamclock-web-1600x960')
        assert engines, 'not running the 1600x960 HamClock from the package, as it must: %s' % processes('hamclock-web')
        log = os.path.join('data', 'diagnostic-log.txt')
        wait_for('its log in the package', lambda: os.path.exists(os.path.join(local, log)), 60)
        def told():
            with open(os.path.join(local, 'HamClock.ini')) as ini:
                return 'ToldMenu=1' in ini.read()
        wait_for('the first-start notice about the menu', told, 10)
        outside = os.path.join(os.environ['LOCALAPPDATA'], 'HamClock', log)
        assert not os.path.exists(outside), 'it wrote outside the package'

        print('View Log opens the log in the package')
        user32 = ctypes.WinDLL('user32')
        user32.FindWindowW.restype = ctypes.c_void_p
        user32.FindWindowW.argtypes = ctypes.c_wchar_p, ctypes.c_wchar_p
        user32.PostMessageW.argtypes = ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t
        user32.PostMessageW(user32.FindWindowW('HamClockTray', None), 0x8002, 2004, 0)   # WM_COMMAND2, IDM_VIEWLOG
        viewers = []                                        # Notepad, or Windows asking which program to use
        wait_for('a program showing the log', lambda: viewers.extend(ps(
            "Get-CimInstance Win32_Process | Where-Object { $_.ProcessId -ne $PID -and $_.CommandLine -like "
            "'*diagnostic-log.txt*' } | ForEach-Object { \"$($_.ProcessId) $($_.CommandLine)\" }").splitlines()) or viewers, 30)
        for v in viewers:
            subprocess.run(['taskkill', '/f', '/pid', v.split()[0]], capture_output=True)
        assert all(os.path.normcase(os.path.join(local, log)) in os.path.normcase(v) for v in viewers), \
            'View Log opened a log outside the package: %s' % viewers

        print('Upload ADIF Log opens its page in the usual browser')
        user32.PostMessageW(user32.FindWindowW('HamClockTray', None), 0x8002, 2006, 0)   # WM_COMMAND2, IDM_ADIF
        browsers = []
        wait_for('a browser showing adif.html', lambda: browsers.extend(ps(
            "Get-CimInstance Win32_Process | Where-Object { $_.ProcessId -ne $PID -and $_.CommandLine -like "
            "'*127.0.0.1:8080/adif.html*' } | ForEach-Object { $_.ProcessId }").split()) or browsers, 60)
        for pid in browsers:
            subprocess.run(['taskkill', '/f', '/t', '/pid', pid], capture_output=True)

        print('closing Settings leaves HamClock running')
        subprocess.run([launchers[0], '--settings'], check=True, timeout=60)
        wait_for('Settings', lambda: user32.FindWindowW('#32770', 'HamClock Settings'), 30)

        print('Settings shows the log as it grows')
        user32.GetDlgItem.restype = ctypes.c_void_p
        user32.GetDlgItem.argtypes = ctypes.c_void_p, ctypes.c_int
        user32.SendMessageW.restype = ctypes.c_ssize_t
        user32.SendMessageW.argtypes = ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_void_p
        box = user32.GetDlgItem(user32.FindWindowW('#32770', 'HamClock Settings'), 1007)          # IDC_LOG

        def shown():
            text = ctypes.create_unicode_buffer(1 << 20)
            user32.SendMessageW(box, 0x000D, len(text), text)                                  # WM_GETTEXT
            return text.value
        wait_for('the log in Settings', lambda: shown().strip(), 10)
        # add to the log ourselves: before its Setup is done, as here, HamClock has little to say
        line = 'a line for the log in Settings, %d' % time.time()
        with open(os.path.join(local, log), 'a') as f:
            f.write(line + '\n')
        wait_for('Settings to show the new line', lambda: line in shown(), 10)

        print('the log scrolls, unless Stop scrolling log is checked')

        def add_lines(last):
            with open(os.path.join(local, log), 'a') as f:
                f.write('more for the log\n' * 100 + last + '\n')
            wait_for(last, lambda: last in shown(), 10)
            time.sleep(1)
            return user32.SendMessageW(box, 0x00CE, 0, None)                                   # EM_GETFIRSTVISIBLELINE
        hold = user32.GetDlgItem(user32.FindWindowW('#32770', 'HamClock Settings'), 1008)        # IDC_HOLD
        top = add_lines('scrolling')
        lines = user32.SendMessageW(box, 0x00BA, 0, None)                                      # EM_GETLINECOUNT
        assert lines - top < 50, 'the log did not scroll: line %d of %d is at the top' % (top, lines)
        user32.SendMessageW(hold, 0x00F5, 0, None)                                             # BM_CLICK
        assert add_lines('not scrolling') == top, 'the log scrolled with Stop scrolling log checked'
        user32.SendMessageW(hold, 0x00F5, 0, None)
        assert user32.SendMessageW(box, 0x00CE, 0, None) > top, 'unchecking Stop scrolling log did not scroll'
        user32.PostMessageW(user32.FindWindowW('#32770', 'HamClock Settings'), 0x0010, 0, 0)     # WM_CLOSE
        wait_for('Settings to close', lambda: not user32.FindWindowW('#32770', 'HamClock Settings'), 30)
        time.sleep(3)
        assert live() and processes('hamclock-web-1600x960'), 'closing Settings stopped HamClock'

        print('quit')
        subprocess.run([launchers[0], '--quit'], check=True, timeout=60)
        wait_for('it to stop', lambda: not live() and not processes('hamclock-web-1600x960'), 30)
    except BaseException:
        for top, _, files in os.walk(local):                # show what HamClock had to say
            for name in files:
                if name.endswith('log.txt'):
                    with open(os.path.join(top, name), errors='replace') as f:
                        print('=== %s\n%s' % (os.path.join(top, name), f.read()[-5000:]))
        raise
    finally:
        print('remove')
        ps("& '%s' -Remove" % INSTALL)
    mine = os.path.join(os.environ['LOCALAPPDATA'], 'Packages', family)
    wait_for('its settings to go with it', lambda: not os.path.exists(mine), 60)


try:
    test('127.0.0.1:%d' % Backend().port)
except BaseException:
    for image in 'HamClock', 'hamclock-web-1600x960':
        subprocess.run(['taskkill', '/f', '/im', image + '.exe'], capture_output=True)
    raise
print('ok')
