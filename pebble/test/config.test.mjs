// The settings page's answer: only what it should contain is taken.
//   node --test pebble/test/*.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
const config = createRequire(import.meta.url)('../src/pkjs/config.js');

const current = {
    screens: [true, true, true, true, true, true], satellites: 'ISS', grid: '',
    server: 'https://ohb.hamclock.app/ham/HamClock/'
};
const reply = (o) => encodeURIComponent(JSON.stringify(o));

test('saved settings', () => {
    const s = config.answer(reply({
        screens: [false, true, true, true, true, false], satellites: 'AO-91', grid: 'DN40',
        server: 'http://192.168.1.5/ham/HamClock/', extra: 1
    }), current);
    assert.deepEqual(s, {
        screens: [false, true, true, true, true, false], satellites: 'AO-91', grid: 'DN40',
        server: 'http://192.168.1.5/ham/HamClock/'
    });
});

test('closed without saving, or a broken answer', () => {
    assert.equal(config.answer('', current), null);
    assert.equal(config.answer('%7Bnot json', current), null);
    assert.deepEqual(config.answer(reply({ screens: [true], server: 'javascript:alert(1)' }), current), current);
});

test('the page shows the current settings, escaped', () => {
    const html = config.page({ ...current, satellites: 'ISS"><script>' });
    assert.ok(html.includes('value="ISS&quot;>&lt;script>"') && html.includes('pebblejs://close#'));
});

test('screen order is normalized and rendered', () => {
    const s = config.answer(reply({ order: [2, 2, 5, 99, -1] }), current);
    assert.deepEqual(s.order, [2, 5, 0, 1, 3, 4]);
    const html = config.page({ ...current, order: [5, 2, 0, 1, 3, 4] });
    assert.ok(html.indexOf('data-i="5"') < html.indexOf('data-i="2"'));
    assert.ok(html.indexOf('data-i="2"') < html.indexOf('data-i="0"'));
});

test('shows cached phone grid in placeholder when available', () => {
    assert.ok(config.page(current, 'CM87').includes('placeholder="CM87 (From the phone)"'));
    assert.ok(config.page(current).includes('placeholder="From the phone"'));
    assert.ok(config.page(current).includes('Version '));
    assert.ok(config.page(current).includes('<button id="save">Send</button>'));
    assert.ok(config.page(current).includes('position:fixed'));
    assert.ok(config.page(current).includes('#save.dirty'));
});

test('server candidates resolve host[:port] and explicit schemes', () => {
    assert.deepEqual(config.serverCandidates('ohb.hamclock.app'),
                     ['https://ohb.hamclock.app/ham/HamClock/', 'http://ohb.hamclock.app/ham/HamClock/']);
    assert.deepEqual(config.serverCandidates('192.168.1.5:8080'),
                     ['https://192.168.1.5:8080/ham/HamClock/', 'http://192.168.1.5:8080/ham/HamClock/']);
    assert.deepEqual(config.serverCandidates('http://192.168.1.5/ham/HamClock/'),
                     ['http://192.168.1.5/ham/HamClock/']);
    assert.deepEqual(config.serverCandidates('https://example.com'),
                     ['https://example.com/ham/HamClock/']);
    assert.deepEqual(config.serverCandidates('javascript:alert(1)'), []);
});
