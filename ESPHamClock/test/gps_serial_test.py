#!/usr/bin/env python3
"""Test HamClock with a simulated GPS on a serial port, on Linux or Windows:

    python3 gps_serial_test.py --install          get the tools it needs, once
    python3 gps_serial_test.py [HAMCLOCK_WEB]     run the test, about 6 minutes

HAMCLOCK_WEB is a hamclock-web-* program: by default ../hamclock-web-800x480, or on Windows the installed HamClock.

The simulator is nmeasim, https://gitlab.com/nmeasim/nmeasim, kept in a Python environment of its own. It sends to one
end of a virtual null modem and HamClock reads the other:
  Windows   com0com, https://sourceforge.net/projects/com0com, as COM20 and COM21. --install needs an administrator
  Linux     tty0tty, https://github.com/freemed/tty0tty, if it's loaded. --install builds and loads it with sudo, until
            the next restart. Without it the test uses a pseudo-terminal, which has no baud rate
"""
import argparse, datetime, functools, os, re, shutil, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
WINDOWS = os.name == 'nt'
TOOLS = os.path.join(os.environ['LOCALAPPDATA'] if WINDOWS else os.path.expanduser('~/.cache'), 'hamclock-gps-test')
PYTHON = os.path.join(TOOLS, *(('Scripts', 'python.exe') if WINDOWS else ('bin', 'python')))
PACKAGES = 'nmeasim==1.1.1.0', 'pyserial==3.5'
TTY0TTY = 'https://github.com/freemed/tty0tty', 'e6334d0cbd5a7956571cd6c01181e3992732af8e'

# the last com0com whose driver 64-bit Windows accepts. its publisher is trusted first, or Windows would stop to ask
COM0COM = r'''
$ErrorActionPreference = 'Stop'
$app = "$env:ProgramFiles\com0com"
$url = 'https://downloads.sourceforge.net/project/com0com/com0com/2.2.2.0/com0com-2.2.2.0-x64-fre-signed.zip'
Invoke-WebRequest -UseBasicParsing -UserAgent Wget -Uri $url -OutFile com0com.zip
if ((Get-FileHash com0com.zip).Hash -ne '3BC7313E8577774CE78CFF4D1C816FAF96CFA48C485BBCC5527D4569F7D5E373') {
    throw 'the com0com download is not the expected one'
}
Expand-Archive com0com.zip .
Start-Process @(Get-ChildItem -Recurse -Filter setup.exe)[0].FullName '/S', "/D=$app" -Wait
$signature = Get-AuthenticodeSignature "$app\com0com.cat"
if ($signature.Status -ne 'Valid') { throw "the com0com driver signature is $($signature.Status)" }
$store = New-Object System.Security.Cryptography.X509Certificates.X509Store 'TrustedPublisher', 'LocalMachine'
$store.Open('ReadWrite')
$store.Add($signature.SignerCertificate)
$store.Close()
Set-Location $app
.\setupc.exe --silent install PortName=COM21,EmuBR=yes PortName=COM20,EmuBR=yes
if ($LASTEXITCODE) { throw "com0com could not make its ports: $LASTEXITCODE" }
'''


def windows_ports():
    """{port: driver's name for it}"""
    import winreg
    ports = {}
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'HARDWARE\DEVICEMAP\SERIALCOMM') as key:
            for i in range(winreg.QueryInfoKey(key)[1]):
                device, port, _ = winreg.EnumValue(key, i)
                ports[port] = device
    except FileNotFoundError:
        pass                                                # no serial ports at all
    return ports


def have_com0com():
    ports = windows_ports()
    return all('com0com' in ports.get(port, '').lower() for port in ('COM20', 'COM21'))


def install_com0com():
    import ctypes
    if have_com0com():
        return
    if subprocess.run(['sc', 'query', 'com0com'], stdout=subprocess.DEVNULL).returncode == 0:
        sys.exit('com0com is already on this PC. Add the ports for this test with its setupc.exe, as administrator:\n'
                 '    setupc install PortName=COM21,EmuBR=yes PortName=COM20,EmuBR=yes')
    if {'COM20', 'COM21'} & set(windows_ports()):
        sys.exit('COM20 or COM21 is already in use on this PC')
    if not ctypes.windll.shell32.IsUserAnAdmin():
        sys.exit('Installing the com0com driver needs a terminal opened with "Run as administrator"')
    env = {k: v for k, v in os.environ.items() if k.upper() != 'PSMODULEPATH'}      # PowerShell 7's breaks this one
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', COM0COM],
                       cwd=tmp, env=env, check=True)
    end = time.time() + 60
    while not have_com0com():                               # Windows starts them in its own time
        if time.time() > end:
            sys.exit('com0com was installed but COM20 and COM21 did not appear')
        time.sleep(1)


def install_tty0tty():
    if os.path.exists('/dev/tnt0'):
        return
    sudo = [] if os.geteuid() == 0 else ['sudo']
    url, commit = TTY0TTY
    try:
        if not os.path.isdir('/lib/modules/%s/build' % os.uname().release):
            raise OSError('the headers for this kernel are not installed')
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run(['git', 'clone', '-q', url, tmp], check=True)
            subprocess.run(['git', '-C', tmp, 'checkout', '-q', commit], check=True)
            subprocess.run(['make', '-C', os.path.join(tmp, 'module')], check=True)
            subprocess.run([*sudo, 'insmod', os.path.join(tmp, 'module', 'tty0tty.ko')], check=True)
        time.sleep(2)                                       # for udev
        subprocess.run([*sudo, 'chown', str(os.getuid()), '/dev/tnt0', '/dev/tnt1'], check=True)
    except (OSError, subprocess.CalledProcessError) as e:
        print('No tty0tty (%s): the test will use a pseudo-terminal' % e)


def install():
    subprocess.run([sys.executable, '-m', 'venv', TOOLS], check=True)
    subprocess.run([PYTHON, '-m', 'pip', 'install', '-q', '--disable-pip-version-check', *PACKAGES], check=True)
    if WINDOWS:
        install_com0com()
    elif sys.platform == 'linux':
        install_tty0tty()
    print('Ready')


def checksum_ok(sentence):
    body, star, check = sentence[1:].partition('*')
    return star and '%02X' % functools.reduce(lambda x, c: x ^ ord(c), body, 0) == check.strip()


def near(a, b):
    return all(abs(x - y) < 0.02 for x, y in zip(a, b))


class Test:
    SEATTLE, SYDNEY = (47.6, -122.3), (-33.87, 151.21)
    AHEAD = datetime.timedelta(hours=3, minutes=17)         # the GPS clock is wrong, to show that HamClock uses it
    ALL = 'GGA', 'GLL', 'GSA', 'GSV', 'RMC', 'VTG', 'ZDA'

    def __init__(self, program):
        sys.dont_write_bytecode = True                      # leave those folders as they are
        sys.path[:0] = HERE, os.path.join(HERE, '..', '..', 'wasm', 'test')
        import hamclock_targets
        self.targets = hamclock_targets
        self.program = program
        self.backend = '127.0.0.1:%d' % hamclock_targets.Backend().port
        self.failed = 0

    def check(self, what, ok, detail=''):
        self.failed += not ok
        print('%s  %s  %s' % ('PASS' if ok else 'FAIL', what, detail), flush=True)
        return ok

    def start(self, port, baud):
        """Start HamClock with a GPS on this port. It has settings of its own, not the user's"""
        self.folder = folder = tempfile.mkdtemp(prefix='hamclock-gps-')
        env = dict(os.environ)
        if WINDOWS:                                         # as HamClock.exe does
            env['PATH'] = os.path.dirname(self.program) + ';' + os.path.join(os.environ['SystemRoot'], 'System32')
            folder = '/' + folder[0].lower() + folder[2:].replace('\\', '/')
        with open(os.path.join(self.folder, 'eeprom'), 'w', newline='\n') as f:
            f.write(self.targets.eeprom_text({'NV_NTPSET': 0, 'NV_USENMEA': 3, 'NV_NMEAFILE': port,
                                              'NV_NMEABAUD': baud}))
        rest = self.targets.free_port()
        with open(os.path.join(self.folder, 'output.txt'), 'w') as out:
            self.engine = subprocess.Popen([self.program, '-k', '-b', self.backend, '-d', folder, '-e', str(rest),
                                            '-w', '-1', '-r', '-1'],
                                           env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
        self.hc = self.targets.hctest.HamClock('http://127.0.0.1:%d' % rest)

    def stop(self):
        self.engine.kill()
        self.engine.wait(20)
        shutil.rmtree(self.folder, ignore_errors=True)

    def log(self):
        text = ''
        for name in 'diagnostic-log.txt', 'output.txt':
            try:
                with open(os.path.join(self.folder, name), errors='replace') as f:
                    text += f.read()
            except FileNotFoundError:
                pass                                        # not yet
        return text

    def logged(self, text, timeout=90):
        end = time.time() + timeout
        while text not in self.log():
            if time.time() > end or self.engine.poll() is not None:
                return False
            time.sleep(0.5)
        return True

    def place(self):
        de = self.hc.text('/get_de.txt')
        return tuple(float(re.search(r'^DE_%s +(\S+)' % which, de, re.M).group(1)) for which in ('lat', 'lng'))

    def check_time(self):
        text = re.search(r'\d{4}-\d\d-\d\d[T ]\d\d:\d\d:\d\d', self.hc.text('/get_time.txt')).group()
        clock = datetime.datetime.fromisoformat(text).replace(tzinfo=datetime.timezone.utc)
        late = (datetime.datetime.now(datetime.timezone.utc) + self.AHEAD - clock).total_seconds()
        self.check('time is from the GPS', abs(late) < 2.5, '%.1f s behind it' % late)

    def gps(self, gps_port, port, baud, sentences, move=False):
        """Run HamClock with a GPS that sends these sentences each second"""
        from nmeasim.models import GpsReceiver
        from nmeasim.simulator import Simulator
        from serial import Serial
        if gps_port:
            out = Serial(gps_port, baud, write_timeout=5)
        else:
            master, slave = os.openpty()
            port, out = os.ttyname(slave), os.fdopen(master, 'wb', 0)
        print('%s at %d baud: %s' % (port, baud, ' '.join(sentences)), flush=True)
        gps = GpsReceiver(date_time=datetime.datetime.now(datetime.timezone.utc) + self.AHEAD, output=sentences)
        gps.lat, gps.lon = self.SEATTLE
        simulator = Simulator(gps=gps)
        simulator.serve(output=out, blocking=False)
        failed = self.failed
        self.start(port, baud)
        try:
            if not self.check('HamClock accepts the port and starts',
                              self.logged('Starting Arduino loop()') and 'Setup: declined' in self.log()):
                return
            self.targets.wait_ready(self.hc)
            self.hc.get('/set_debug?name=NMEA&level=1')     # log each sentence
            time.sleep(5)
            self.check_time()
            self.check('place is from the GPS', near(self.place(), self.SEATTLE), self.place())
            if move:
                with simulator.lock:
                    gps.lat, gps.lon = self.SYDNEY
                print('      moved the GPS to Sydney, HamClock follows within 5 minutes ...', flush=True)
                end = time.time() + 330
                while not near(self.place(), self.SYDNEY) and time.time() < end:
                    time.sleep(5)
                self.check('HamClock followed it', near(self.place(), self.SYDNEY), self.place())
                self.check_time()
            got = re.findall(r'NMEA: fgets .*?: (\$.*)', self.log())
            whole = sum(map(bool, map(checksum_ok, got)))
            self.check('sentences arrive whole', got and whole == len(got) and 'NMEA: bad' not in self.log(),
                       '%d of %d' % (whole, len(got)))
        finally:
            if self.failed > failed:
                print(self.log()[-3000:])
            self.stop()
            simulator.kill()
            out.close()

    def run(self):
        if WINDOWS:
            ports = 'COM21', 'COM20'
        elif os.access('/dev/tnt0', os.W_OK) and os.access('/dev/tnt1', os.R_OK):
            ports = '/dev/tnt0', '/dev/tnt1'
        else:
            ports = None, None
        self.gps(*ports, 9600, self.ALL, move=True)
        self.gps(*ports, 38400, self.ALL)
        self.gps(*ports, 4800, ('GGA', 'GSA', 'RMC'))       # all of them would take longer than a second

        print('no such port')
        self.start('COM99' if WINDOWS else '/dev/no-such-port', 9600)
        self.check('HamClock opens Setup', self.logged('Setup: running'))
        self.stop()
        print('%d FAILED' % self.failed if self.failed else 'ok')
        return self.failed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--install', action='store_true', help='install the simulator and the virtual null modem')
    ap.add_argument('program', nargs='?', metavar='HAMCLOCK_WEB', default=os.path.join(
        os.environ['LOCALAPPDATA'], 'Programs', 'HamClock', 'engine', 'usr', 'bin', 'hamclock-web-800x480.exe')
        if WINDOWS else os.path.join(HERE, '..', 'hamclock-web-800x480'))
    args = ap.parse_args()
    if args.install:
        return install()
    try:
        import nmeasim, serial                              # noqa: F401
    except ImportError:
        if os.path.normcase(sys.prefix) == os.path.normcase(TOOLS) or not os.path.exists(PYTHON):
            sys.exit('The GPS simulator is not installed, first run this with --install')
        sys.exit(subprocess.run([PYTHON, *sys.argv]).returncode)
    if not os.path.isfile(args.program):
        sys.exit('No %s, build or install HamClock first' % os.path.abspath(args.program))
    if WINDOWS and not have_com0com():
        sys.exit('No com0com ports COM20 and COM21, first run this with --install')
    sys.exit(Test(os.path.abspath(args.program)).run() > 0)


if __name__ == '__main__':
    main()
