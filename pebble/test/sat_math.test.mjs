// The same checks as ios/test/passes_test.cpp: times worked out with another orbit model (SGP4).
//   node --test pebble/test/*.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
const { Satellite, observer, nextPass, passes, parseSatellites } = createRequire(import.meta.url)('../src/pkjs/sat_math.js');

const near = (got, want, within, what) =>
    assert.ok(Math.abs(got - want) <= within, `${what}: ${got.toFixed(1)}, expected ${want}`);

const iss = new Satellite('1 25544U 98067A   26353.12609834  .00003584  00000-0  70952-4 0  9999',
                          '2 25544  51.6317 104.7647 0006919 144.0649 216.0806 15.49920572600426');
const qo100 = new Satellite('1 43700U 18090A   26353.31901110  .00000172  00000-0  00000-0 0  9997',
                            '2 43700   0.0115  42.8396 0002402 266.9064 278.8277  1.00272032 29533');
const slc = observer(40.7608, -111.891);        // Salt Lake City
const t0 = 1797786000;                          // 2026-12-20 17:00 UTC

test('epoch', () => near(iss.epoch(), 1797649294.9, 5, 'epoch'));

test('ISS pass over Salt Lake City', () => {
    const p = nextPass(iss, slc, t0, 1);
    near(p.rise - t0, 4321.5, 10, 'rise');
    near(p.set - t0, 4941.5, 10, 'set');
    near(p.peak - t0, 4632.5, 15, 'peak');
    near(p.riseAz, 293.9, 1, 'rise azimuth');
    near(p.setAz, 162.5, 1, 'set azimuth');
    near(p.peakEl, 17.9, 0.5, 'peak elevation');
    near(iss.look(slc, t0 + 4632.5).az, 228.3, 3, 'azimuth at the peak');

    const during = nextPass(iss, slc, p.peak, 1);
    near(during.rise - t0, p.rise - t0, 2, 'under way: same rise');
    near(during.set - t0, p.set - t0, 2, 'under way: same set');

    near(nextPass(iss, slc, p.set + 60, 1).rise - t0, 58675, 10, 'the next one');
    assert.equal(nextPass(iss, slc, t0, 1 / 24), null, 'none in the hour before');
    assert.ok(passes(iss, slc, t0, 1).length >= 2, 'several in a day');
});

test('geostationary QO-100', () => {
    assert.equal(nextPass(qo100, slc, t0, 1), null, 'never from Salt Lake City');
    const p = nextPass(qo100, observer(52.5, 13.4), t0, 1);
    assert.ok(p && p.rise === null && p.set === null, 'always up from Berlin');
});

test('satellite list', () => {
    const list = parseSatellites('ISS\n' + '1 25544U 98067A   26353.12609834  .00003584  00000-0  70952-4 0  9999\n' +
        '2 25544  51.6317 104.7647 0006919 144.0649 216.0806 15.49920572600426\nbroken\n1 short\n2 short\n');
    assert.deepEqual(list.map((s) => s.name), ['ISS']);
});
