"""A HamClock to test, whichever port runs it: tests talk to it through its RESTful API.

Targets:
  NativeTarget   launches a native hamclock-web-* binary (hctest.py's Managed)
  UrlTarget      a HamClock that's already running, at a URL (a Pi, the launcher, the iOS app)
  WasmTarget     the browser build in a browser, in wasm_target.py (the only part that knows
                 about devserver.py and Playwright)

This module uses only the standard library and ESPHamClock/test/hctest.py, and finds the repo from
its own location or $HAMCLOCK_REPO, so it can move to a shared folder as it is.
"""
import os, re, socket, sys, time

def find_repo():
    d = os.environ.get('HAMCLOCK_REPO') or os.path.dirname(os.path.abspath(__file__))
    while True:
        if os.path.isfile(os.path.join(d, 'ESPHamClock', 'test', 'hctest.py')):
            return d
        up = os.path.dirname(d)
        if up == d:
            raise RuntimeError('cannot find the HamClock repo (ESPHamClock/test/hctest.py); '
                               'set HAMCLOCK_REPO')
        d = up


REPO = find_repo()
sys.path.insert(0, os.path.join(REPO, 'ESPHamClock', 'test'))
_dont_write = sys.dont_write_bytecode
sys.dont_write_bytecode = True          # no __pycache__ left in ESPHamClock/test
import hctest                                                   # noqa: E402
sys.dont_write_bytecode = _dont_write

EEPROM_CSV = os.path.join(REPO, 'doc', 'eeprom', 'hceeprom.csv')

# what every test HamClock starts with: hctest.py's Managed's call and place, and the beacon box
# showing space weather (bit 4, BRB_SHOW_SWSTATS) rather than NCDXF, whose beacons move on the map
# every few seconds and upset screen comparisons
DEFAULT_SETTINGS = {'NV_CALLSIGN': 'W1AW', 'NV_DE_LAT': 41.7, 'NV_DE_LNG': -72.7, 'NV_DE_GRID': 'FN31pr',
                    'NV_BRB_ROTSET': 1 << 4}


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
    s.close()
    return port


def eeprom_text(settings=None):
    """HamClock's settings file, as text, with DEFAULT_SETTINGS and these"""
    ee = hctest.Eeprom(EEPROM_CSV)
    for k, v in {**DEFAULT_SETTINGS, **(settings or {})}.items():
        ee.set(k, v)
    return ''.join('%08X %02X\n' % (a, v) for a, v in enumerate(ee.buf))


class Backend(hctest.MockBackend):
    """hctest.py's mock backend (On the Air spots and a small country file, 404 for the rest), plus
    more countries than the US, and headers added to every reply (Remote_Addr, as the real one)"""

    # prefix: (lat, lng, DXCC entity)
    MORE_PREFIXES = {'VE': (56.1, -106.3, 1), 'G': (52.4, -1.5, 223), 'JA': (36.2, 138.3, 339),
                     'VK': (-25.3, 133.8, 150), 'DL': (51.2, 10.4, 230), 'ZS': (-30.6, 22.9, 462),
                     'PY': (-14.2, -51.9, 108), 'LU': (-38.4, -63.6, 100)}

    def __init__(self, headers=None, **kw):
        kw.setdefault('hamclock_now', time.time())
        super().__init__(**kw)
        self.headers = dict(headers or {})
        outer, base = self, self.httpd.RequestHandlerClass

        class H(base):
            def end_headers(self):
                for k, v in outer.headers.items():
                    self.send_header(k, v)
                super().end_headers()

        self.httpd.RequestHandlerClass = H

    _CTY_MORE = None

    @classmethod
    def cty(cls):
        """hctest.py's table with MORE_PREFIXES added, still grouped by first character in order"""
        if cls._CTY_MORE is None:
            base = super().cty().decode()
            rows = [l for l in base.splitlines() if l and not l.startswith('#')]
            rows += ['%s %.1f %.1f %d' % (p, *v) for p, v in cls.MORE_PREFIXES.items()]
            rows.sort(key=lambda r: r.split()[0])
            body = '# synthetic cty table for the HamClock tests\n' + '\n'.join(rows) + '\n'
            pad = '# padding to satisfy the 800000 byte minimum size check ..........\n'
            body += pad * ((810000 - len(body)) // len(pad) + 1)
            cls._CTY_MORE = body.encode()
        return cls._CTY_MORE

    @property
    def url(self):
        return 'http://127.0.0.1:%d' % self.port


def pane_value(v):
    """a pane's choices as get_config.txt shows them, as set_pane takes them"""
    return re.sub(r'\s+rotating in \d+ seconds$', '', v).replace(' ', '') or 'off'


def wait_ready(hc, timeout=180):
    """until HamClock answers and accepts changes: while it shows a menu, its setup or an animation
    (the New Year fireworks) it refuses all but get_ and a few other commands, so set Pane1 to what
    it shows until that's accepted"""
    t0, why = time.time(), 'no answer'
    while time.time() - t0 < timeout:
        try:
            panes = hctest.snapshot_panes(hc)
            n = 1 if 1 in panes else min(panes)
            hc.set_pane(n, pane_value(panes[n]))
            return
        except Exception as e:                  # not up yet, or refused for now
            why = str(e)
        time.sleep(2)
    raise RuntimeError('HamClock not ready after %d s: %s' % (timeout, why[:200]))


class MissingBuild(Exception):
    """the build or binary to test isn't there: the tests skip, saying what to build"""


class Target:
    """a running HamClock: .hc is hctest.HamClock for its RESTful API"""
    name = '?'
    hc = None
    backend = None

    def start(self):
        raise NotImplementedError

    def stop(self):
        pass

    def logs(self):
        """{name: path} of logs worth keeping when a test fails"""
        return {}

    def screenshot(self, path):
        """save what HamClock shows, as PNG"""
        self.hc.capture().save_png(path)


class NativeTarget(Target):
    name = 'native'

    # time from the computer (2, NTPSC_OS in setup.cpp), not NTP: with no network native HamClock
    # moves on through its NTP servers, which changes get_config.txt's TimeFrom line between
    # hctest.py's before and after (the browser build always uses the computer's time)
    NATIVE_SETTINGS = {'NV_NTPSET': 2}

    def __init__(self, binary, outdir, settings=None, backend=None):
        self.binary, self.outdir = os.path.abspath(binary), outdir
        self.settings = {**DEFAULT_SETTINGS, **self.NATIVE_SETTINGS, **(settings or {})}
        self.backend = backend or Backend()
        self.managed = None

    def start(self):
        if not os.path.isfile(self.binary):
            raise MissingBuild('no hamclock-web binary %s (make -C ESPHamClock hamclock-web-800x480, '
                               'or see --native-binary)' % self.binary)
        home = os.path.join(self.outdir, 'native-home')
        os.makedirs(home, exist_ok=True)
        port = free_port()
        self.managed = hctest.Managed(self.binary, port=port, backend='127.0.0.1:%d' % self.backend.port,
                                      eeprom_csv=EEPROM_CSV, settings=self.settings, workdir=home)
        try:
            self.managed.start()
        except SystemExit as e:                 # Managed reports a failed boot this way
            raise RuntimeError(str(e)) from None
        self.hc = hctest.HamClock('http://127.0.0.1:%d' % port)
        wait_ready(self.hc)

    def stop(self):
        if self.managed:
            self.managed.stop()
        self.backend.stop()

    def logs(self):
        return {'hamclock.log': self.managed.logpath} if self.managed else {}


class UrlTarget(Target):
    """a HamClock already running somewhere; tests leave it as they found it, where they can"""
    name = 'url'

    def __init__(self, url):
        self.url = url.rstrip('/')

    def start(self):
        self.hc = hctest.HamClock(self.url)
        wait_ready(self.hc, timeout=30)
