// HamClock PebbleOS plugin: serves Space Weather (spacewx/current) and satellite pass (satellites/satellites)
// readings to complication-capable watchfaces. Bundled as a standalone file inside the .pbw, so it
// carries no require() calls. Reuses localStorage settings/place/orbits written by src/pkjs/index.js.

var DEFAULT_SERVER = 'https://ohb.hamclock.app/ham/HamClock/';
var DEFAULT_SATS = 'ISS, SO-50, RS-44';

function safeJson(key) {
    try { return JSON.parse(localStorage.getItem(key)) || null; } catch (e) { return null; }
}

function settings() {
    var s = safeJson('settings') || {};
    return {
        satellites: s.satellites || DEFAULT_SATS,
        grid: s.grid || '',
        server: s.server || 'ohb.hamclock.app',
    };
}

function serverCandidates(raw) {
    var s = String(raw || '').trim();
    if (!s) return [DEFAULT_SERVER];
    if (/^https?:\/\//i.test(s)) {
        if (!/^https?:\/\/[^/]+\//.test(s)) s = s.replace(/\/?$/, '/ham/HamClock/');
        else s = s.replace(/\/?$/, '/');
        return [s];
    }
    if (/^[a-z][a-z0-9+.-]*:/i.test(s) && !/^[^/:]+:\d+(\/|$)/.test(s)) return [DEFAULT_SERVER];
    if (s.indexOf('/') < 0) s += '/ham/HamClock/';
    else s = s.replace(/\/?$/, '/');
    return ['https://' + s, 'http://' + s];
}

// Updated at build time in .github/workflows/pebble.yml (standalone plugin bundle has no require()).
var APP_VERSION = '0.0.0';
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
    return 'HamClock-pebble/' + APP_VERSION + ' (id ' + installId() + ' up ' + up + ') crc 1';
}

function getUrl(url, done) {
    if (typeof fetch !== 'function') return done(null);
    fetch(url, { headers: { 'User-Agent': userAgent() } }).then(function (res) {
        return res.ok ? res.text() : null;
    }).then(done, function () {
        done(null);
    });
}

function get(page, done) {
    var candidates = serverCandidates(settings().server);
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

function getAll(pages, done) {
    var names = Object.keys(pages), texts = {}, left = names.length;
    names.forEach(function (name) {
        get(pages[name], function (text) { texts[name] = text; if (--left === 0) done(texts); });
    });
}

function lines(text) {
    return String(text || '').split(/\r?\n/).map(function (l) { return l.trim(); }).filter(Boolean);
}

function numbers(text) {
    return lines(text).map(Number).filter(function (n) { return !isNaN(n); });
}

function last(list, ok) {
    for (var i = list.length - 1; i >= 0; i--) if (ok(list[i])) return list[i];
    return null;
}

function shortText(s) { return { shortText: { text: String(s) } }; }
function numAndText(v, digits, prefix) {
    return { numericValue: { value: v }, shortText: { text: (prefix ? prefix + ' ' : '') + (digits > 0 ? v.toFixed(digits) : String(Math.round(v))) } };
}

function xrayClass(xray) {
    if (xray === null) return null;
    if (xray < 1e-8) return 'A0.0';
    var power = Math.min(-4, Math.floor(Math.log(xray) / Math.LN10));
    return ['A', 'B', 'C', 'M', 'X'][8 + power] + (xray * Math.pow(10, -power)).toFixed(1);
}

function spaceWxResponse(w) {
    var props = {
        name: shortText('Space Weather'),
        summary: shortText('SFI ' + (w.flux !== null ? Math.round(w.flux) : '-') + ' Kp ' + (w.kp !== null ? w.kp.toFixed(1) : '-')),
    };
    if (w.flux !== null) props.sfi = numAndText(w.flux, 0, 'SFI');
    if (w.sunspots !== null) props.sunspots = numAndText(w.sunspots, 0, 'SSN');
    if (w.kp !== null) props.kp = numAndText(w.kp, 1, 'Kp');
    if (w.xray !== null) props.xray = shortText(w.xray);
    if (w.storms !== null) props.storms = shortText(w.storms);
    return { instances: [{ instanceId: 'current', properties: props }] };
}

function handleSpaceWx(respond) {
    var cached = safeJson('spacewx_cache');
    if (cached && cached.data && Date.now() - (cached.date || 0) < 10 * 60 * 1000) {
        return respond.data(spaceWxResponse(cached.data));
    }
    getAll({
        flux: 'solar-flux/solarflux-99.txt',
        sunspots: 'ssn/ssn-31.txt',
        kp: 'geomag/kindex.txt',
        xray: 'xray/xray.txt',
        storms: 'NOAASpaceWX/noaaswx.txt',
    }, function (t) {
        var f = numbers(t.flux), flux = f.length === 99 ? f[89] : null;
        var sl = last(lines(t.sunspots), function () { return true; });
        var sv = sl ? Number(sl.split(/\s+/).pop()) : NaN;
        var sunspots = !isNaN(sv) ? sv : null;
        var k = numbers(t.kp), kp = k.length === 72 ? last(k.slice(0, 56), function (v) { return v >= 0 && v <= 9; }) : null;
        var xl = last(lines(t.xray), function (l) { return l.charAt(0) === '2'; });
        var xv = xl ? Number(xl.split(/\s+/).pop()) : NaN;
        var xray = !isNaN(xv) && xv > 0 ? xrayClass(xv) : null;
        var st = lines(t.storms).map(function (l) { return l.split(/\s+/); }).filter(function (p) { return p.length === 5; });
        var storms = st.length === 3 ? st.map(function (p) { return p[0] + p[1]; }).join(' ') : null;

        if (flux === null && kp === null && sunspots === null) {
            return respond.data(cached && cached.data ? spaceWxResponse(cached.data) : { instances: [] });
        }
        var data = { flux: flux, sunspots: sunspots, kp: kp, xray: xray, storms: storms };
        localStorage.setItem('spacewx_cache', JSON.stringify({ date: Date.now(), data: data }));
        respond.data(spaceWxResponse(data));
    });
}

// ---- Next satellite pass (compact P13 matching src/pkjs/sat_math.js)

var RE = 6378.137, FL = 1 / 298.257224, GM = 3.986e5, J2 = 1.08263e-3;
var YT = 365.2421874, WE = 2 * Math.PI + 2 * Math.PI / YT, YG = 2014, G0 = 99.5828, RAD = Math.PI / 180;

function fnday(y, m, d) {
    if (m < 3) { m += 12; y--; }
    return Math.floor(y * 365.25) + Math.floor((m + 1) * 30.6) + d - 428;
}
var EPOCH_DN = fnday(1970, 1, 1);

function gridCenter(g) {
    var m = /^([A-R]{2})([0-9]{2})([A-X]{2})?$/.exec(String(g).trim().toUpperCase());
    if (!m) return null;
    var c = function (s, i) { return s.charCodeAt(i); };
    var lng = (c(m[1], 0) - 65) * 20 + (c(m[2], 0) - 48) * 2 - 180;
    var lat = (c(m[1], 1) - 65) * 10 + (c(m[2], 1) - 48) - 90;
    if (m[3]) return { lat: lat + (c(m[3], 1) - 65) / 24 + 1 / 48, lng: lng + (c(m[3], 0) - 65) / 12 + 1 / 24 };
    return { lat: lat + 0.5, lng: lng + 1 };
}

function withPlace(done) {
    var fromGrid = gridCenter(settings().grid);
    if (fromGrid) return done(fromGrid);
    var saved = safeJson('place');
    if (typeof navigator === 'undefined' || !navigator.geolocation) return done(saved);
    navigator.geolocation.getCurrentPosition(function (pos) {
        var p = { lat: pos.coords.latitude, lng: pos.coords.longitude };
        localStorage.setItem('place', JSON.stringify(p));
        done(p);
    }, function () { done(saved); }, { timeout: 10000, maximumAge: 600000 });
}

function observer(lat, lng) {
    var la = lat * RAD, lo = lng * RAD;
    var U = [Math.cos(la) * Math.cos(lo), Math.cos(la) * Math.sin(lo), Math.sin(la)];
    var E = [-Math.sin(lo), Math.cos(lo), 0];
    var N = [-Math.sin(la) * Math.cos(lo), -Math.sin(la) * Math.sin(lo), Math.cos(la)];
    var RP = RE * (1 - FL), XX = RE * RE, ZZ = RP * RP;
    var D = Math.sqrt(XX * Math.cos(la) * Math.cos(la) + ZZ * Math.sin(la) * Math.sin(la));
    return { U: U, E: E, N: N, O: [(XX / D) * U[0], (XX / D) * U[1], (ZZ / D) * U[2]] };
}

function Sat(l1, l2) {
    var YE = parseInt(l1.substring(18, 20), 10);
    YE += YE < 58 ? 2000 : 1900;
    var TE = parseFloat(l1.substring(20, 32));
    this.M2 = parseFloat(l1.substring(33, 43)) * RAD;
    this.IN = parseFloat(l2.substring(8, 16)) * RAD;
    this.RA = parseFloat(l2.substring(17, 25)) * RAD;
    this.EC = parseFloat(l2.substring(26, 33)) / 1e7;
    this.WP = parseFloat(l2.substring(34, 42)) * RAD;
    this.MA = parseFloat(l2.substring(43, 51)) * RAD;
    this.MM = 2 * Math.PI * parseFloat(l2.substring(52, 63));
    this.DE = fnday(YE, 1, 0) + Math.floor(TE);
    this.TE = TE - Math.floor(TE);
    this.N0 = this.MM / 86400;
    this.A0 = Math.pow(GM / (this.N0 * this.N0), 1 / 3);
    this.B0 = this.A0 * Math.sqrt(1 - this.EC * this.EC);
    var PC = RE * this.A0 / (this.B0 * this.B0);
    PC = 1.5 * J2 * PC * PC * this.MM;
    var CI = Math.cos(this.IN);
    this.QD = -PC * CI;
    this.WD = PC * (5 * CI * CI - 1) / 2;
    this.DC = -2 * this.M2 / (3 * this.MM);
}

Sat.prototype.look = function (obs, when) {
    var days = when / 86400, DN = EPOCH_DN + Math.floor(days), TN = days - Math.floor(days);
    var T = (DN - this.DE) + (TN - this.TE);
    var DT = this.DC * T / 2, KD = 1 + 4 * DT, KDP = 1 - 7 * DT;
    var M = this.MA + this.MM * T * (1 - 3 * DT);
    M -= Math.trunc(M / (2 * Math.PI)) * 2 * Math.PI;
    var EA = M, C_EA, S_EA, D;
    for (var i = 0; i < 50; i++) {
        C_EA = Math.cos(EA); S_EA = Math.sin(EA);
        D = (EA - this.EC * S_EA - M) / (1 - this.EC * C_EA);
        EA -= D;
        if (Math.abs(D) < 1e-5) break;
    }
    var Sx = this.A0 * KD * (C_EA - this.EC), Sy = this.B0 * KD * S_EA;
    var AP = this.WP + this.WD * T * KDP, CW = Math.cos(AP), SW = Math.sin(AP);
    var RAAN = this.RA + this.QD * T * KDP, CQ = Math.cos(RAAN), SQ = Math.sin(RAAN);
    var CI = Math.cos(this.IN), SI = Math.sin(this.IN);
    var SAT = [Sx * (CW * CQ - SW * CI * SQ) + Sy * (-SW * CQ - CW * CI * SQ),
               Sx * (CW * SQ + SW * CI * CQ) + Sy * (-SW * SQ + CW * CI * CQ),
               Sx * (SW * SI) + Sy * (CW * SI)];
    var GHAA = G0 * RAD + (this.DE - fnday(YG, 1, 0) + this.TE) * WE + WE * T;
    var CG = Math.cos(-GHAA), SG = Math.sin(-GHAA);
    var S = [SAT[0] * CG - SAT[1] * SG, SAT[0] * SG + SAT[1] * CG, SAT[2]];
    var R = [S[0] - obs.O[0], S[1] - obs.O[1], S[2] - obs.O[2]];
    var range = Math.sqrt(R[0] * R[0] + R[1] * R[1] + R[2] * R[2]);
    R = [R[0] / range, R[1] / range, R[2] / range];
    var u = R[0] * obs.U[0] + R[1] * obs.U[1] + R[2] * obs.U[2];
    var e = R[0] * obs.E[0] + R[1] * obs.E[1] + R[2] * obs.E[2];
    var n = R[0] * obs.N[0] + R[1] * obs.N[1] + R[2] * obs.N[2];
    var az = Math.atan2(e, n) / RAD;
    if (az < 0) az += 360;
    var el = Math.asin(Math.max(-1, Math.min(1, u))) / RAD;
    el += (1000 / 1010) * (283 / (273 + 10)) * 1.02 / Math.tan((el + 10.3 / (el + 5.11)) * RAD) / 60;
    return { el: el, az: az };
};

function nextPass(sat, obs, from) {
    var end = from + 86400, STEP = 30;
    function up(t) { return sat.look(obs, t).el >= -0.4 && sat.look(obs, t + 1).el >= -0.4; }
    function edge(a, b) {
        var atA = up(a);
        while (b - a > 0.5) { var mid = (a + b) / 2; if (up(mid) === atA) a = mid; else b = mid; }
        return b;
    }
    var t, rise = null, set = null, start = from;
    if (up(from)) {
        for (t = from - STEP; t > from - 86400 && rise === null; t -= STEP)
            if (!up(t)) rise = start = edge(t, t + STEP);
    } else {
        t = from + STEP;
        while (!up(t)) { t += STEP; if (t > end) return null; }
        rise = start = edge(t - STEP, t);
    }
    var stop = end;
    for (t = Math.max(start, from) + STEP; t < end + STEP && set === null; t += STEP)
        if (!up(t)) set = stop = edge(t - STEP, t);
    var peakEl = -90, a = start, b = stop;
    for (var round = 0; round < 2; round++) {
        var dt = (b - a) / 100, peak = a;
        for (var i = 0; i <= 100; i++) {
            var el = sat.look(obs, a + i * dt).el;
            if (el > peakEl) { peakEl = el; peak = a + i * dt; }
        }
        a = Math.max(start, peak - dt);
        b = Math.min(stop, peak + dt);
    }
    return { rise: rise, set: set, start: start, peakEl: peakEl,
             riseAz: sat.look(obs, start).az, setAz: sat.look(obs, stop).az };
}

function parseSatellites(text) {
    var ls = String(text || '').split(/\r?\n/), found = [];
    for (var i = 0; i + 2 < ls.length; i++) {
        if (ls[i + 1].indexOf('1 ') === 0 && ls[i + 2].indexOf('2 ') === 0 &&
            ls[i + 1].length >= 68 && ls[i + 2].length >= 68)
            found.push({ name: ls[i].trim(), line1: ls[i + 1], line2: ls[i + 2] });
    }
    return found;
}

function compass(az) { return ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][Math.round(az / 45) % 8]; }
function countdown(sec) {
    var s = Math.max(0, Math.round(sec)), pad = function (n) { return (n < 10 ? '0' : '') + n; };
    return s >= 3600 ? Math.floor(s / 3600) + 'h' + pad(Math.floor(s / 60) % 60) : Math.floor(s / 60) + ':' + pad(s % 60);
}
function hhmm(sec) {
    var d = new Date(sec * 1000), pad = function (n) { return (n < 10 ? '0' : '') + n; };
    return pad(d.getHours()) + ':' + pad(d.getMinutes());
}

function withOrbits(done) {
    var saved = localStorage.getItem('orbits'), date = Number(localStorage.getItem('orbits_date')) || 0;
    if (saved && Date.now() - date < 12 * 3600 * 1000) return done(saved);
    get('esats/esats.txt', function (text) {
        if (text && parseSatellites(text).length) {
            localStorage.setItem('orbits', text);
            localStorage.setItem('orbits_date', String(Date.now()));
            return done(text);
        }
        done(saved);
    });
}

function handleNextPass(respond) {
    withPlace(function (place) {
        if (!place) return respond.data({ instances: [] });
        withOrbits(function (orbits) {
            if (!orbits) return respond.data({ instances: [] });
            var wanted = settings().satellites.split(',').map(function (n) { return n.trim().toUpperCase(); });
            var obs = observer(place.lat, place.lng), now = Date.now() / 1000, best = null;
            parseSatellites(orbits).forEach(function (s) {
                if (wanted.indexOf(s.name.toUpperCase()) < 0) return;
                var p = nextPass(new Sat(s.line1, s.line2), obs, now);
                if (p && (!best || p.start < best.pass.start)) best = { name: s.name, pass: p };
            });
            if (!best) return respond.data({ instances: [] });
            var p = best.pass, up = p.rise === null || p.rise <= now;
            var el = Math.round(p.peakEl);
            var status = up
                ? (p.set !== null ? 'Dn ' + countdown(p.set - now) : 'Up')
                : 'Up ' + countdown(p.rise - now);
            var summary = up
                ? best.name + ' up ' + el + '\u00b0'
                : best.name + ' ' + hhmm(p.rise) + ' ' + el + '\u00b0';
            respond.data({
                instances: [{
                    instanceId: 'satellites',
                    properties: {
                        name: shortText(best.name),
                        summary: shortText(summary),
                        peakEl: { numericValue: { value: el }, shortText: { text: 'El ' + el + '\u00b0' } },
                        direction: shortText(compass(p.riseAz) + '>' + compass(p.setAz)),
                        status: shortText(status),
                    },
                }],
            });
        });
    });
}

Pebble.registerSourceHandler(function (request, respond) {
    if (request.category === 'spacewx') return handleSpaceWx(respond);
    if (request.category === 'satellites') return handleNextPass(respond);
    respond.data({ instances: [] });
});
