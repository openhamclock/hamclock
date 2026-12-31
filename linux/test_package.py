"""Run every program of an installed hamclock package, with a stand-in for the backend:

    xvfb-run -s '-screen 0 3200x1920x24' python3 linux/test_package.py 4.35b07

The argument is the version they must report. Not as root, which hides permission problems.
Without a display, as on RHEL 10, which has no Xvfb, it runs only the web servers."""

import os, subprocess, sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'wasm', 'test'))
from hamclock_targets import EEPROM_CSV, Backend, hctest, wait_ready     # noqa: E402

assert os.path.realpath('/usr/bin/hamclock') == '/usr/bin/hamclock-800x480'
backend = Backend()
for target in ('hamclock', 'hamclock-web') if os.environ.get('DISPLAY') else ('hamclock-web',):
    for w, h in (800, 480), (1600, 960), (2400, 1440), (3200, 1920):
        program = '/usr/bin/%s-%dx%d' % (target, w, h)
        version = subprocess.run([program, '-v'], stderr=subprocess.PIPE, check=True, text=True).stderr
        assert sys.argv[1] in version.split(), version
        m = hctest.Managed(program, port=18080, backend='127.0.0.1:%d' % backend.port, eeprom_csv=EEPROM_CSV)
        m.start()
        try:
            hc = hctest.HamClock('http://127.0.0.1:18080')
            wait_ready(hc)
            frame = hc.capture()
            assert (frame.w, frame.h) == (w, h), (frame.w, frame.h)
        finally:
            m.stop()
        print('ok', program, flush=True)
