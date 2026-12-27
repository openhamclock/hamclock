// The same checks as ios/test/watch_data_test.swift, so the Pebble takes the same values as HamClock.
//   node --test pebble/test/*.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
const p = createRequire(import.meta.url)('../src/pkjs/parsers.js');

const hf = ['HF,80m-40m,day,Fair', 'HF,30m-20m,day,Good', 'HF,17m-15m,day,Poor', 'HF,12m-10m,day,Poor',
            'HF,80m-40m,night,Good', 'HF,30m-20m,night,Fair', 'HF,17m-15m,night,Poor', 'HF,12m-10m,night,Poor'];

test('space weather', () => {
    const w = p.spaceWeather({
        flux: [...Array(99).keys()].join('\n'),                    // three a day, today's last is [89]
        sunspots: '2026 12 18 54\n2026 12 19 55',
        kp: [...Array(72).keys()].map((i) => i === 55 ? '2.33' : i === 60 ? '5.00' : i > 63 ? '8.00' : i === 57 ? '-1' : '1.00').join('\n'),
        xray: '2026  12 19  1839   00000  00000     4.69e-09    2.40e-06',
        storms: 'R  0 1 1 1\nS  0 0 0 0\nG  2 0 1 1',
        hamqsl: ['# HamQSL', 'SOLAR,muf,,NoRpt', ...hf].join('\n'),
    });
    assert.equal(w.flux, 89); assert.equal(w.sunspots, 55); assert.equal(w.kp, 2.33); assert.equal(w.kpForecast, 5);
    assert.equal(p.xrayClass(w.xray), 'C2.4'); assert.equal(w.storms, 'R0 S0 G2');
    assert.deepEqual(w.bands[0], { name: '80-40', day: 'Fair', night: 'Good' }); assert.equal(w.bands.length, 4);
});

test('short or broken files give nothing', () => {
    const w = p.spaceWeather({ flux: '100', sunspots: '<html>', kp: '1', xray: '2026 12 19 1839 0 0 -1.00e+05 -1.00e+05',
                               storms: 'R 0', hamqsl: hf.slice(0, -1).join('\n') });
    assert.deepEqual(Object.values(w), [null, null, null, null, null, null, null]);
    assert.equal(p.xrayClass(w.xray), null);
});

test('on the air', () => {
    const air = p.activations(['#call,Hz,unix,mode,grid,lat,lng,park,org',
        'N0POO,14258000,1797710436,,EN11wf,41.2151,-96.1611,US-5658,POTA', 'broken,line',
        'GM4LLD/P,3580000,1797711487,AM,IO76,56.79689,-5.00367,GM/WS-001,SOTA',
        'N0POO,14258100,1797710000,SSB,EN11wf,41.2151,-96.1611,US-5658,POTA'].join('\n'));
    assert.deepEqual(air.map((a) => a.call), ['GM4LLD/P', 'N0POO']);
    assert.equal(air[1].mhz, 14.258); assert.equal(air[1].mode, '');
    assert.equal(air[0].program, 'SOTA'); assert.equal(air[0].reference, 'GM/WS-001');
});

test('grid squares and live spots', () => {
    assert.equal(p.grid(40.7608, -111.891), 'DN40'); assert.equal(p.grid(-33.9, 151.2), 'QF56');
    assert.equal(p.grid(90, 180), 'RR99'); assert.equal(p.grid(-90, -180), 'AA00');
    const spots = p.bandSpots(['1797711654,DN40FQ,W4LOO,FN13FB,N2EPE,CW,14052512,6',
        '1797711645,DN40DH,N7MPD,QF56,VK2ABC,FT8,14076285,-14', '1797711645,DN40DH,N7MPD,??,N0GRID,FT8,14076285,-14',
        '1797711630,DN40DH,N7MPD,DM37LR,W7DRO,FT8,7076286,-22', '1797711630,DN40DH,N7MPD,DM37LR,W7DRO,FT8,9000000,-22'].join('\n'),
        40.7608, -111.891);
    assert.deepEqual(spots.map((s) => s.band), ['20', '40']); assert.deepEqual(spots.map((s) => s.count), [2, 1]);
    assert.ok(Math.abs(spots[0].farthest - 12900) < 150, 'Salt Lake City to Sydney');
});

test('grid square centers', () => {
    assert.deepEqual(p.gridCenter('DN40'), { lat: 40.5, lng: -111 });
    const c = p.gridCenter('dn40bs');
    assert.ok(Math.abs(c.lat - 40.771) < 0.01 && Math.abs(c.lng - (-111.875)) < 0.01, JSON.stringify(c));
    assert.equal(p.gridCenter('ZZ99'), null); assert.equal(p.gridCenter(''), null);
});

test('countdown and compass', () => {
    assert.equal(p.countdown(245), '4:05'); assert.equal(p.countdown(7500), '2h05');
    assert.equal(p.compass(350), 'N'); assert.equal(p.compass(135), 'SE');
});
