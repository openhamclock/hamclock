"""pytest setup for the HamClock tests: options, markers and the shared HamClock.

  pytest wasm/test                          everything that runs unattended (needs a browser build)
  pytest wasm/test -m "not hamclock"        only the quick tests that don't start a HamClock
  pytest wasm/test --target native          the HamClock tests against a native hamclock-web-*
  pytest wasm/test --target url --url http://pi.local:8080    ... against one that's running
  pytest wasm/test -m manual                the ones left out by default (see the README)
"""
import os, re, shutil

import pytest

from hamclock_targets import REPO, MissingBuild, NativeTarget, UrlTarget

HERE = os.path.dirname(os.path.abspath(__file__))


def default_build():
    for d in ('build', 'dist'):
        path = os.path.join(REPO, 'wasm', d, '800x480')
        if os.path.isfile(os.path.join(path, 'hamclock.wasm')):
            return path
    return os.path.join(REPO, 'wasm', 'build', '800x480')


def pytest_addoption(parser):
    g = parser.getgroup('hamclock')
    g.addoption('--target', choices=('wasm', 'native', 'url'), default='wasm',
                help='which HamClock the HamClock tests use (default: wasm, the browser build)')
    g.addoption('--build', default=default_build(),
                help='browser build folder for --target wasm (default: wasm/build/800x480, '
                     'else wasm/dist/800x480)')
    g.addoption('--browser', choices=('chromium', 'firefox', 'webkit'), default='chromium',
                help='browser for --target wasm (default: chromium)')
    g.addoption('--headed', action='store_true', help='show the browser (--target wasm)')
    g.addoption('--native-binary', default=os.path.join(REPO, 'ESPHamClock', 'hamclock-web-800x480'),
                help='hamclock-web-* binary for --target native')
    g.addoption('--url', help='RESTful URL of a running HamClock for --target url, '
                              'e.g. http://127.0.0.1:8080')
    g.addoption('--hc-out', default=os.path.join(HERE, 'out'),
                help='where logs and screenshots go (default: wasm/test/out)')


MARKER = '.hamclock-test-output'


def pytest_configure(config):
    """start each run with an empty --hc-out, but empty only a folder these tests made"""
    out = config.option.hc_out = os.path.abspath(config.getoption('--hc-out'))
    if os.path.isdir(out) and os.listdir(out):
        if not os.path.exists(os.path.join(out, MARKER)):
            raise pytest.UsageError('--hc-out %s has files these tests did not write: '
                                    'give an empty or new folder' % out)
        shutil.rmtree(out)
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, MARKER), 'w').close()


def pytest_collection_modifyitems(config, items):
    markexpr = config.getoption('-m') or ''
    target = config.getoption('--target')
    for item in items:
        if 'manual' in item.keywords and 'manual' not in markexpr:
            item.add_marker(pytest.mark.skip(reason='manual: run with -m manual'))
        elif 'wasm' in item.keywords and 'hamclock' in item.keywords and target != 'wasm':
            item.add_marker(pytest.mark.skip(reason='browser build only (--target wasm)'))


def make_target(config, outdir, **kw):
    """a not-yet-started HamClock as the options ask; kw: settings, backend, devserver_args"""
    target = config.getoption('--target')
    if target == 'native':
        kw.pop('devserver_args', None)
        return NativeTarget(config.getoption('--native-binary'), outdir, **kw)
    if target == 'url':
        if not config.getoption('--url'):
            raise pytest.UsageError('--target url needs --url')
        return UrlTarget(config.getoption('--url'))
    from wasm_target import WasmTarget
    return WasmTarget(config.getoption('--build'), outdir, browser=config.getoption('--browser'),
                      headed=config.getoption('--headed'), **kw)


def start_target(config, outdir, **kw):
    t = make_target(config, outdir, **kw)
    try:
        t.start()
    except MissingBuild as e:
        t.stop()
        pytest.skip(str(e))
    except Exception:
        save_logs(t, os.path.join(outdir, 'start-failed'))
        t.stop()
        raise
    return t


def save_logs(t, base):
    """copy a target's logs next to base, so a failed CI run keeps them"""
    for name, path in t.logs().items():
        try:
            if os.path.abspath(path) != os.path.abspath(base + '-' + name):
                shutil.copy(path, base + '-' + name)
        except OSError:
            pass


@pytest.fixture(scope='session')
def hc_out(pytestconfig):
    return pytestconfig.getoption('--hc-out')


@pytest.fixture(scope='session')
def hamclock(pytestconfig, hc_out):
    """the shared HamClock (a Target; .hc is its RESTful API). Tests put back what they change."""
    t = start_target(pytestconfig, os.path.join(hc_out, 'hamclock'))
    yield t
    t.stop()


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_makereport(item, call):
    """on a failure, keep what HamClock showed and its logs so far"""
    rep = (yield).get_result()
    if rep.when == 'call' and rep.failed:
        t = item.funcargs.get('hamclock') if hasattr(item, 'funcargs') else None
        if t is not None and t.hc is not None:
            base = os.path.join(item.config.getoption('--hc-out'),
                                re.sub(r'[^A-Za-z0-9_.-]+', '_', item.nodeid)[-120:])
            try:
                t.screenshot(base + '.png')
            except Exception:
                pass
            save_logs(t, base)
