// The phone side of the HamClock Pebble app: downloads from HamClock's data server, works out satellite passes,
// and sends the watch short rows to show. See ../../DESIGN.md.
//
// To the watch: TYPE 1 the screens to show (ORDER), 2 a row (SCREEN, INDEX, COUNT, ROW "title|right|subtitle|color"),
// 3 a screen's status line (SCREEN, ROW), 4 the scope (ROW name, RISE, SET, TRACK az/2,el pairs).
// From the watch: TYPE 10 asks for a screen again (SCREEN; INDEX picks a pass for the scope).
// In rows and status lines, @ and a unix time is shown as that time in the watch's own style.

var parsers = require('./parsers');
var sats = require('./sat_math');
var config = require('./config');

var SCOPE = 0, PASSES = 1, SPACEWX = 2, BANDS = 3, ONTA = 4, LIVE = 5;
var MAX_ROWS = 10, TRACK_POINTS = 32;
var GREEN = 1, YELLOW = 2, RED = 3, CYAN = 4;

var DEFAULTS = { screens: [true, true, true, true, true, true], order: [0, 1, 2, 3, 4, 5],
                 satellites: 'ISS, SO-50, RS-44', grid: '', server: 'ohb.hamclock.app' };

function settings() {
    var s = {};
    try { s = JSON.parse(localStorage.getItem('settings')) || {}; } catch (e) { s = {}; }
    for (var k in DEFAULTS) if (s[k] === undefined || s[k] === '' && k !== 'grid') s[k] = DEFAULTS[k];
    return s;
}

// ---- talking to the watch, one message at a time

var queue = [], busy = false;

function send(msg) {
    queue.push({ msg: msg, tries: 0 });
    if (!busy) next();
}

function next() {
    if (!queue.length) { busy = false; return; }
    busy = true;
    var item = queue[0];
    Pebble.sendAppMessage(item.msg, function () { queue.shift(); next(); }, function () {
        if (++item.tries >= 3) queue.shift();
        setTimeout(next, 500);
    });
}

function clip(s, n) { s = String(s); return s.length > n ? s.substring(0, n) : s; }

function sendRows(screen, rows, status) {
    rows = rows.slice(0, MAX_ROWS);
    if (!rows.length) send({ TYPE: 2, SCREEN: screen, INDEX: 0, COUNT: 0, ROW: '' });
    rows.forEach(function (r, i) {
        send({ TYPE: 2, SCREEN: screen, INDEX: i, COUNT: rows.length,
               ROW: [clip(r[0], 15), clip(r[1] || '', 11), clip(r[2] || '', 31), r[3] || 0].join('|') });
    });
    sendStatus(screen, status);
}

function sendStatus(screen, status) { send({ TYPE: 3, SCREEN: screen, ROW: clip(status, 31) }); }

function sendOrder() {
    var s = settings(), order = [], on = s.screens, seq = config.normalizeOrder(s.order);
    for (var i = 0; i < seq.length; i++) if (on[seq[i]] !== false) order.push(seq[i]);
    send({ TYPE: 1, ORDER: order.length ? order : [SPACEWX] });
}

// ---- downloads

// Replaced at build time from ESPHamClock/version.cpp (see .github/workflows/pebble.yml).
var HC_VERSION = '__HC_VERSION__';
var STARTED_AT = Date.now();

function installId() {
    var id = Number(localStorage.getItem('install_id'));
    if (!id || id < 1 || id >= 0xFFFFFFFF || Math.floor(id) !== id) {
        id = Math.floor(Math.random() * 0xFFFFFFFE) + 1;
        localStorage.setItem('install_id', String(id));
    }
    return id;
}

function userAgent() {
    var up = Math.max(0, Math.floor((Date.now() - STARTED_AT) / 1000));
    return 'HamClock-pebble/' + HC_VERSION + ' (id ' + installId() + ' up ' + up + ') crc 1';
}

function getUrl(url, done) {
    var xhr = new XMLHttpRequest(), finished = false;
    var finish = function (text) { if (!finished) { finished = true; done(text); } };
    xhr.onload = function () { finish(xhr.status === 200 ? xhr.responseText : null); };
    xhr.onerror = function () { finish(null); };
    setTimeout(function () { finish(null); }, 20000);
    xhr.open('GET', url);
    xhr.setRequestHeader('User-Agent', userAgent());
    xhr.send();
}

function get(page, done) {
    var candidates = config.serverCandidates(settings().server);
    if (!candidates.length) candidates = config.serverCandidates('');
    var cached = localStorage.getItem('server_base');
    if (cached && candidates.indexOf(cached) > 0) {
        candidates = [cached].concat(candidates.filter(function (c) { return c !== cached; }));
    }
    var i = 0;
    (function tryNext() {
        if (i >= candidates.length) return done(null);
        var base = candidates[i++];
        getUrl(base + page, function (text) {
            if (text !== null) {
                if (cached !== base) localStorage.setItem('server_base', base);
                return done(text);
            }
            tryNext();
        });
    })();
}

/// several pages at once, then done with their texts by name
function getAll(pages, done) {
    var names = Object.keys(pages), texts = {}, left = names.length;
    names.forEach(function (name) {
        get(pages[name], function (text) { texts[name] = text; if (--left === 0) done(texts); });
    });
}

// ---- where the watch is

function withPlace(done) {
    var fromGrid = parsers.gridCenter(settings().grid);
    if (fromGrid) return done(fromGrid);
    var saved = null;
    try { saved = JSON.parse(localStorage.getItem('place')); } catch (e) { saved = null; }
    navigator.geolocation.getCurrentPosition(function (pos) {
        var p = { lat: pos.coords.latitude, lng: pos.coords.longitude };
        localStorage.setItem('place', JSON.stringify(p));
        done(p);
    }, function () { done(saved); }, { timeout: 15000, maximumAge: 600000 });
}

// ---- the screens

function level(v, yellow, red) { return v === null ? 0 : v < yellow ? GREEN : v < red ? YELLOW : RED; }
function fixed(v, digits) { return v === null ? '-' : v.toFixed(digits); }

function spaceWeather() {
    getAll({ flux: 'solar-flux/solarflux-99.txt', sunspots: 'ssn/ssn-31.txt', kp: 'geomag/kindex.txt',
             xray: 'xray/xray.txt', storms: 'NOAASpaceWX/noaaswx.txt', hamqsl: 'hamqsl/hamqsl-cond.csv' }, function (t) {
        var w = parsers.spaceWeather(t);
        if (w.flux === null && w.kp === null && w.bands === null) {
            sendStatus(SPACEWX, 'Could not get space weather');
            sendStatus(BANDS, 'Could not get conditions');
            return;
        }
        // Cache for the bundled PebbleOS plugin so complication reads succeed immediately
        localStorage.setItem('spacewx_cache', JSON.stringify({
            date: Date.now(),
            data: { flux: w.flux, sunspots: w.sunspots, kp: w.kp, xray: parsers.xrayClass(w.xray), storms: w.storms },
        }));
        var rows = [['Solar Flux', fixed(w.flux, 0), '', YELLOW], ['Sunspots', fixed(w.sunspots, 0), '', CYAN],
                    ['Kp', fixed(w.kp, 1), '', level(w.kp, 4, 5)],
                    ['X-Ray', parsers.xrayClass(w.xray) || '-', '', level(w.xray, 1e-5, 1e-4)],
                    [w.storms || '-', '', '', 0]];
        if (w.kpForecast !== null)
            rows.push(['Kp ' + w.kpForecast.toFixed(1) + ' next day', '', '', level(w.kpForecast, 4, 5)]);
        sendRows(SPACEWX, rows, 'SFI ' + fixed(w.flux, 0) + '  Kp ' + fixed(w.kp, 1));
        if (w.bands) {
            var best = w.bands.filter(function (b) { return b.day === 'Good'; })[0] || w.bands[0];
            sendRows(BANDS, w.bands.map(function (b) { return [b.name, b.day, b.night, 0]; }),
                     best.name + 'm ' + best.day + ' by day');
        } else {
            sendStatus(BANDS, 'Could not get conditions');
        }
    });
}

function onTheAir() {
    getAll({ main: 'ONTA/onta.txt', iota: 'ONTA/iota_spots.txt', xonta: 'ONTA/xonta_spots.txt' }, function (t) {
        if (t.main === null) return sendStatus(ONTA, 'Could not get spots');
        var now = Date.now() / 1000;
        var list = parsers.activations([t.main, t.iota || '', t.xonta || ''].join('\n'));
        sendRows(ONTA, list.map(function (a) {
            return [a.call, a.mhz.toFixed(3), a.program + ' ' + a.reference + ' ' + a.mode + ' ' +
                    Math.max(0, Math.floor((now - a.time) / 60)) + 'm', 0];
        }), list.length ? list.length + ' on the air' : 'Nobody on the air');
    });
}

function liveSpots() {
    withPlace(function (place) {
        if (!place) return sendStatus(LIVE, 'Set your grid in settings');
        var grid = parsers.grid(place.lat, place.lng);
        get('fetchPSKReporter.pl?ofgrid=' + grid + '&maxage=1800', function (text) {
            if (text === null) return sendStatus(LIVE, 'Could not get spots');
            var bands = parsers.bandSpots(text, place.lat, place.lng);
            sendRows(LIVE, bands.map(function (b) {
                return [b.band + 'm', b.count + (b.count === 1 ? ' spot' : ' spots'),
                        'farthest ' + Math.round(b.farthest) + ' km', 0];
            }), bands.length ? 'Heard from ' + grid + ', 30 min' : 'No spots from ' + grid + ' in 30 min');
        });
    });
}

var lastPasses = [];

/// the orbits, downloaded again when half a day old; the old ones stay if that fails
function withOrbits(done) {
    var saved = localStorage.getItem('orbits'), date = Number(localStorage.getItem('orbits_date')) || 0;
    if (saved && Date.now() - date < 12 * 3600 * 1000) return done(saved);
    get('esats/esats.txt', function (text) {
        if (text && sats.parseSatellites(text).length) {
            localStorage.setItem('orbits', text);
            localStorage.setItem('orbits_date', String(Date.now()));
            return done(text);
        }
        done(saved);
    });
}

function satellitePasses(scopeIndex) {
    withPlace(function (place) {
        if (!place) { sendStatus(PASSES, 'Set your grid in settings'); return sendScope(null); }
        withOrbits(function (orbits) {
            if (!orbits) { sendStatus(PASSES, 'Could not get orbits'); return sendScope(null); }
            var wanted = settings().satellites.split(',').map(function (n) { return n.trim().toUpperCase(); });
            var all = sats.parseSatellites(orbits).filter(function (s) { return wanted.indexOf(s.name.toUpperCase()) >= 0; });
            var obs = sats.observer(place.lat, place.lng), now = Date.now() / 1000;
            lastPasses = [];
            all.forEach(function (s) {
                var sat = new sats.Satellite(s.line1, s.line2);
                sats.passes(sat, obs, now, 1).forEach(function (p) {
                    lastPasses.push({ name: s.name, sat: sat, obs: obs, pass: p });
                });
            });
            lastPasses.sort(function (a, b) { return a.pass.start - b.pass.start; });
            lastPasses = lastPasses.slice(0, MAX_ROWS);
            if (!all.length) sendStatus(PASSES, 'None of your satellites found');
            else sendRows(PASSES, lastPasses.map(function (x) {
                var p = x.pass;
                return [x.name, p.rise !== null && p.rise > now ? '@' + Math.round(p.rise) : 'Up',
                        Math.round(p.peakEl) + '\u00b0 ' + parsers.compass(p.riseAz) + '>' + parsers.compass(p.setAz) +
                        (p.rise !== null && p.set !== null ? ' ' + parsers.countdown(p.set - p.rise) : ''), 0];
            }), lastPasses.length ? 'Next ' + lastPasses[0].name + ' @' + Math.round(lastPasses[0].pass.start)
                                  : 'No passes within a day');
            var first = lastPasses[0];
            sendStatus(SCOPE, !first ? 'No passes within a day' : first.name +
                       (first.pass.start > now ? ' rises @' + Math.round(first.pass.start) : ' up now'));
            sendScope(lastPasses[scopeIndex || 0] || null);
        });
    });
}

/// the pass's track, evenly from start to stop, for the watch to draw and follow
function sendScope(x) {
    if (!x) return send({ TYPE: 4, ROW: '', RISE: 0, SET: 0, TRACK: [] });
    var p = x.pass, track = [];
    var stop = p.set === null ? p.start + 3600 : p.stop;
    for (var i = 0; i < TRACK_POINTS; i++) {
        var look = x.sat.look(x.obs, p.start + (stop - p.start) * i / (TRACK_POINTS - 1));
        track.push(Math.round(look.az / 2) % 180, Math.max(0, Math.min(90, Math.round(look.el))));
    }
    send({ TYPE: 4, ROW: clip(x.name, 15), RISE: Math.round(p.start), SET: Math.round(stop), TRACK: track });
}

function refresh(screen, index) {
    if (screen === SCOPE || screen === PASSES) satellitePasses(index);
    else if (screen === SPACEWX || screen === BANDS) spaceWeather();
    else if (screen === ONTA) onTheAir();
    else if (screen === LIVE) liveSpots();
}

// ---- events

Pebble.addEventListener('ready', function () {
    sendOrder();
    spaceWeather();
    satellitePasses(0);
});

Pebble.addEventListener('appmessage', function (e) {
    var d = e.payload;
    if (d.TYPE === 10) refresh(d.SCREEN, d.INDEX);
});

Pebble.addEventListener('showConfiguration', function () {
    var saved = null;
    try { saved = JSON.parse(localStorage.getItem('place')); } catch (e) { saved = null; }
    var phoneGrid = saved ? parsers.grid(saved.lat, saved.lng) : '';
    Pebble.openURL('data:text/html,' + encodeURIComponent(config.page(settings(), phoneGrid)));
});

Pebble.addEventListener('webviewclosed', function (e) {
    var s = e && e.response ? config.answer(e.response, settings()) : null;
    if (!s) return;
    localStorage.setItem('settings', JSON.stringify(s));
    localStorage.removeItem('server_base');
    localStorage.removeItem('orbits_date');     // other satellites may need the list again
    sendOrder();
    spaceWeather();
    satellitePasses(0);
});
