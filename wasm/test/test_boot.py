"""HamClock starts, draws its screen, reaches its backend and answers its RESTful API."""
import re, time

import pytest

pytestmark = pytest.mark.hamclock


def test_answers(hamclock):
    sys_txt = hamclock.hc.text('/get_sys.txt')
    assert re.search(r'^Version\s+\S+', sys_txt, re.M), sys_txt[:300]
    # UpTime counts from the first time anything asks, and is left out while it's 0
    for _ in range(10):
        if re.search(r'^UpTime\s+\d+d\d\d:\d\d:\d\d', hamclock.hc.text('/get_sys.txt'), re.M):
            break
        time.sleep(0.5)
    else:
        pytest.fail('no UpTime in get_sys.txt')


def test_settings_used(hamclock):
    """the seeded settings file was read: our call and grid, not a first-run setup"""
    if hamclock.name == 'url':
        pytest.skip("a running HamClock keeps its own settings")
    de = hamclock.hc.text('/get_de.txt')
    assert re.search(r'^Call\s+W1AW\s*$', de, re.M), de[:300]
    assert re.search(r'FN31', de), de[:300]


def test_screen_drawn(hamclock):
    f = hamclock.hc.capture()
    assert f.w >= 800 and f.h >= 480 and f.w * 3 == f.h * 5, (f.w, f.h)
    # the test backend has no map images, so the map is black; the rest is drawn
    assert f.nonblack((0, 0, f.w - 1, f.h - 1)) > f.w * f.h // 50, 'screen is nearly all black'


def test_backend_reached(hamclock):
    if hamclock.backend is None:
        pytest.skip('no test backend for a running HamClock')
    assert hamclock.backend.requests, 'HamClock asked the test backend for nothing'
    assert all(p.startswith('/ham/HamClock/') for p in hamclock.backend.requests), \
        hamclock.backend.requests[:5]


@pytest.mark.wasm
def test_no_page_errors(hamclock):
    """nothing went wrong in the browser: no page errors, aborts or wasm traps"""
    with open(hamclock.logs()['page.log'], errors='replace') as f:
        bad = [l for l in f if re.search(r'PAGE ERROR|Aborted|RuntimeError|out of memory', l)]
    assert not bad, ''.join(bad[:10])


@pytest.mark.wasm
def test_tab_icon(hamclock):
    """the page's tab icons are served, and the browser asked for one"""
    import urllib.request
    with urllib.request.urlopen(hamclock.ds.url + '/hamclock.ico', timeout=10) as r:
        assert r.status == 200 and r.read(4) == b'\x00\x00\x01\x00'       # an ICO file
    with urllib.request.urlopen(hamclock.ds.url + '/hamclock.png', timeout=10) as r:
        assert r.status == 200 and r.read(8) == b'\x89PNG\r\n\x1a\n'      # a PNG file
    hamclock.pump()
    with open(hamclock.ds.log_path, errors='replace') as f:
        log = f.read()
    assert '"GET /hamclock.ico HTTP/1.1" 200' in log or '"GET /hamclock.png HTTP/1.1" 200' in log, \
        'the browser never asked for an icon'
