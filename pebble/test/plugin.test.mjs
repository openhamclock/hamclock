// Verifies the standalone PebbleOS plugin responds with valid readings for both declared sources.
//   node --test pebble/test/*.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';

function loadPlugin(fixtures, storage = {}) {
    let handler;
    const store = new Map(Object.entries(storage));
    const localStorage = {
        getItem: (k) => (store.has(k) ? store.get(k) : null),
        setItem: (k, v) => store.set(k, String(v)),
    };
    const headers = [];
    // Omit XMLHttpRequest to match PebbleOS plugin runtime, which forbids it in favor of fetch().
    const fetch = async (url, init) => {
        headers.push(init && init.headers);
        const key = Object.keys(fixtures).find((k) => url.endsWith(k));
        return key
            ? { ok: true, status: 200, text: async () => fixtures[key] }
            : { ok: false, status: 404, text: async () => '' };
    };
    const throwTimer = () => { throw new Error('setTimeout is not available to plugins'); };
    const sandbox = {
        Pebble: { registerSourceHandler: (fn) => { handler = fn; } },
        localStorage,
        fetch,
        setTimeout: throwTimer,
        clearTimeout: throwTimer,
        console,
        Date,
        Math,
    };
    const hcVersion = fs.readFileSync(new URL('../../ESPHamClock/version.cpp', import.meta.url), 'utf8')
        .match(/hc_version = "([^"]+)"/)[1];
    const code = fs.readFileSync(new URL('../src/plugin/index.js', import.meta.url), 'utf8')
        .replace('__HC_VERSION__', hcVersion);
    vm.runInNewContext(code, sandbox);
    const query = (request) => new Promise((resolve) => handler(request, { data: resolve }));
    query.store = store;
    query.headers = headers;
    query.hcVersion = hcVersion;
    return query;
}

test('plugin serves spacewx/current reading', async () => {
    const flux = Array.from({ length: 99 }, (_, i) => (i === 89 ? '155' : '100')).join('\n');
    const kp = Array.from({ length: 72 }, (_, i) => (i === 55 ? '2.7' : '1')).join('\n');
    const query = loadPlugin({
        'solar-flux/solarflux-99.txt': flux,
        'ssn/ssn-31.txt': '2026 12 27 88\n',
        'geomag/kindex.txt': kp,
        'xray/xray.txt': '2026 12 27 1200 0 0 0 2.4e-6\n',
        'NOAASpaceWX/noaaswx.txt': 'R 1 0 0 0\nS 0 0 0 0\nG 2 0 0 0\n',
    });
    const res = await query({ kind: 'source', category: 'spacewx', item: 'current' });
    assert.equal(res.instances.length, 1);
    const p = res.instances[0].properties;
    assert.equal(p.summary.shortText.text, 'SFI 155 Kp 2.7');
    assert.equal(p.sfi.numericValue.value, 155);
    assert.equal(p.sfi.shortText.text, 'SFI 155');
    assert.equal(p.sunspots.numericValue.value, 88);
    assert.equal(p.sunspots.shortText.text, 'SSN 88');
    assert.equal(p.kp.numericValue.value, 2.7);
    assert.equal(p.kp.shortText.text, 'Kp 2.7');
    assert.equal(p.xray.shortText.text, 'C2.4');
    assert.equal(p.storms.shortText.text, 'R1 S0 G2');
    assert.ok(query.store.has('spacewx_cache'));
    assert.ok(query.headers.length > 0);
    const id = query.store.get('install_id');
    assert.ok(Number(id) >= 1 && Number(id) < 0xFFFFFFFF);
    const uaRe = new RegExp(`^HamClock-pebble/${query.hcVersion} \\(id ${id} up \\d+\\) crc 1$`);
    assert.ok(query.headers.every((h) => h && uaRe.test(h['User-Agent'])));
});

test('plugin serves satellites/satellites reading with cold orbits cache', async () => {
    const tle = [
        'ISS',
        '1 25544U 98067A   26100.50000000  .00016717  00000-0  29812-3 0  9999',
        '2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.49815350 99999',
    ].join('\n');
    const query = loadPlugin(
        { 'esats/esats.txt': tle },
        {
            settings: JSON.stringify({ satellites: 'ISS', grid: 'CM87', server: 'ohb.hamclock.app' }),
        },
    );
    const res = await query({ kind: 'source', category: 'satellites', item: 'satellites' });
    assert.equal(res.instances.length, 1);
    const p = res.instances[0].properties;
    assert.equal(p.name.shortText.text, 'ISS');
    assert.ok(/^El \d+°$/.test(p.peakEl.shortText.text));
    assert.ok(p.direction.shortText.text.includes('>'));
    assert.ok(/^(Up|Dn)( \S+)?$/.test(p.status.shortText.text));
    assert.equal(query.store.get('orbits'), tle);
    assert.ok(Number(query.store.get('orbits_date')) > 0);
});
