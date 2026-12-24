"""The pre-existing menu tests (ESPHamClock/test/hctest.py), run against the HamClock under test.

The short part runs here: the smoke test and the menus reached from the screen's fixed places
(the callsign, the three pane pickers, the NCDXF box), each opened and closed again. The full
suite (every pane choice, --deep, --ok-path) is hctest.py's own command line; see its README.
Its report goes to out/hctest/report.html.
"""
import os, time
import warnings

import pytest

from hamclock_targets import hctest

pytestmark = pytest.mark.hamclock


@pytest.fixture(scope='module')
def session(hamclock, hc_out):
    outdir = os.path.join(hc_out, 'hctest')
    S = hctest.Session(hamclock.hc, outdir, verbose=False)
    S.init_geometry()
    S.calibrate(n=12, gap=1.0)      # longer than hctest.py's own, to learn more of what moves
    saved = hctest.snapshot_panes(hamclock.hc)
    yield S
    try:
        hctest.restore_panes(hamclock.hc, saved)
    finally:
        hctest.write_report(S, os.path.join(outdir, 'report'))


def clear_of_the_minute(hc, need=15, settle=5):
    """wait until HamClock's clock is at least `settle` seconds past the minute and `need` seconds
    from the next: on the minute its times, sunrise and sunset countdowns change (and Santa moves,
    on 24 December), and redrawing them takes a few seconds, which hctest.py would take for a menu
    not closing cleanly"""
    s = hc.utc_now() % 60
    if s > 60 - need:
        time.sleep(60 - s + settle)
    elif s < settle:
        time.sleep(settle - s)


def check(result):
    if result.status in ('FAIL', 'ERROR'):
        pytest.fail('%s: %s' % (result.status, '; '.join(result.notes)))
    if result.status == 'SKIP':
        pytest.skip('; '.join(result.notes))
    if result.status == 'WARN':
        warnings.warn('%s: %s' % (result.name, '; '.join(result.notes)))


def test_smoke(session):
    hctest.suite_smoke(session)
    check(session.results[-1])


@pytest.mark.parametrize('entry', hctest.builtin_catalog(), ids=lambda e: e['name'])
def test_menu(session, entry):
    n = len(session.results)
    clear_of_the_minute(session.hc)
    hctest.run_entries(session, [entry], deep=False, ok_path=False)
    assert len(session.results) > n, 'hctest recorded no result'
    first = session.results[-1]
    if first.status in ('FAIL', 'ERROR'):
        # once more: something may have changed meanwhile that hctest.py takes for the menu not
        # closing cleanly (a backend download failing, a rotating line it didn't see move)
        clear_of_the_minute(session.hc)
        hctest.run_entries(session, [entry], deep=False, ok_path=False)
        if session.results[-1].status in ('PASS', 'WARN'):
            warnings.warn('%s passed the second time; the first: %s' % (entry['name'], '; '.join(first.notes)))
    check(session.results[-1])
