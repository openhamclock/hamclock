// The server's files into what the watch shows, taking the same values as HamClock and the Apple Watch app
// (ios/Watch/Shared/SpaceWeather.swift and ios/Watch/App/Spots.swift). Missing or broken data gives null, not wrong numbers.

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

/// from the text of each file: { flux, sunspots, kp, kpForecast, xray, storms, bands }
function spaceWeather(files) {
    var w = { flux: null, sunspots: null, kp: null, kpForecast: null, xray: null, storms: null, bands: null };
    // 99 values, three a day; the last 9 are predictions
    var f = numbers(files.flux);
    if (f.length === 99) w.flux = f[89];
    // year month day number
    var s = last(lines(files.sunspots), function () { return true; });
    if (s && !isNaN(Number(s.split(/\s+/).pop()))) w.sunspots = Number(s.split(/\s+/).pop());
    // 72 values, eight a day; the last 16 are predictions. HamClock ignores those outside 0 to 9, too
    var k = numbers(files.kp), inRange = function (v) { return v >= 0 && v <= 9; };
    if (k.length === 72) {
        w.kp = last(k.slice(0, 56), inRange);
        var next = k.slice(56, 64).filter(inRange);
        w.kpForecast = next.length ? Math.max.apply(null, next) : null;
    }
    // date, time, ..., short, long; -1e5 if missing
    var x = last(lines(files.xray), function (l) { return l.charAt(0) === '2'; });
    if (x) { var v = Number(x.split(/\s+/).pop()); if (v > 0) w.xray = v; }
    // a line each for R, S and G: now and three days of predictions
    var st = lines(files.storms).map(function (l) { return l.split(/\s+/); })
        .filter(function (p) { return p.length === 5; });
    if (st.length === 3) w.storms = st.map(function (p) { return p[0] + p[1]; }).join(' ');
    // such as "HF,80m-40m,day,Fair"
    var h = lines(files.hamqsl).map(function (l) { return l.split(','); })
        .filter(function (p) { return p.length === 4 && p[0] === 'HF'; });
    var bands = [];
    h.forEach(function (day) {
        if (day[2] !== 'day') return;
        var night = h.filter(function (p) { return p[1] === day[1] && p[2] === 'night'; })[0];
        if (night) bands.push({ name: day[1].replace(/m/g, ''), day: day[3], night: night[3] });
    });
    if (bands.length === 4) w.bands = bands;
    return w;
}

/// such as C2.4, as xrayLevel() in wifi.cpp
function xrayClass(xray) {
    if (xray === null) return null;
    if (xray < 1e-8) return 'A0.0';
    var power = Math.min(-4, Math.floor(Math.log(xray) / Math.LN10));
    return ['A', 'B', 'C', 'M', 'X'][8 + power] + (xray * Math.pow(10, -power)).toFixed(1);
}

/// call,Hz,unix,mode,grid,lat,lng,park,org: newest first, one per call, reference and program
function activations(text) {
    var seen = {};
    return lines(text).map(function (l) {
        var f = l.split(',');
        if (f.length !== 9 || l.charAt(0) === '#' || isNaN(Number(f[1])) || isNaN(Number(f[2]))) return null;
        return { call: f[0], mhz: Number(f[1]) / 1e6, time: Number(f[2]), mode: f[3], reference: f[7], program: f[8] };
    }).filter(Boolean).sort(function (a, b) { return b.time - a.time; }).filter(function (a) {
        var id = a.call + ' ' + a.reference + ' ' + a.program;
        if (seen[id]) return false;
        return (seen[id] = true);
    });
}

var BANDS = [['160', 1800, 2000], ['80', 3500, 4000], ['60', 5250, 5450], ['40', 7000, 7300], ['30', 10100, 10150],
             ['20', 14000, 14350], ['17', 18068, 18168], ['15', 21000, 21450], ['12', 24890, 24990],
             ['10', 28000, 29700], ['6', 50000, 54000], ['2', 144000, 148000]];

/// the first four characters of the Maidenhead grid square, such as DN40
function grid(lat, lng) {
    var x = Math.min(Math.max(lng + 180, 0), 359.999), y = Math.min(Math.max(lat + 90, 0), 179.999);
    var L = 'ABCDEFGHIJKLMNOPQR';
    return L.charAt(Math.floor(x / 20)) + L.charAt(Math.floor(y / 10)) + (Math.floor(x / 2) % 10) + (Math.floor(y) % 10);
}

/// the center of a grid square, or null
function center(g) {
    var m = /^([A-R])([A-R])([0-9])([0-9])/.exec(String(g).toUpperCase());
    if (!m) return null;
    var c = function (i) { return m[i].charCodeAt(0); };
    return { lat: (c(2) - 65) * 10 + c(4) - 48 - 90 + 0.5, lng: (c(1) - 65) * 20 + (c(3) - 48) * 2 - 180 + 1 };
}

/// km
function distance(lat1, lng1, lat2, lng2) {
    var r = Math.PI / 180;
    var a = Math.pow(Math.sin((lat2 - lat1) * r / 2), 2) +
        Math.cos(lat1 * r) * Math.cos(lat2 * r) * Math.pow(Math.sin((lng2 - lng1) * r / 2), 2);
    return 2 * 6371 * Math.asin(Math.min(1, Math.sqrt(a)));
}

/// unix,tx grid,tx call,rx grid,rx call,mode,Hz,snr: the bands with spots, busiest first
function bandSpots(text, lat, lng) {
    var found = BANDS.map(function (b) { return { band: b[0], count: 0, farthest: 0 }; });
    lines(text).forEach(function (l) {
        var f = l.split(','), there = f.length === 8 ? center(f[3]) : null, khz = Number(f[6]) / 1000;
        if (!there || isNaN(khz)) return;
        for (var i = 0; i < BANDS.length; i++) {
            if (khz >= BANDS[i][1] && khz <= BANDS[i][2]) {
                found[i].count++;
                found[i].farthest = Math.max(found[i].farthest, distance(lat, lng, there.lat, there.lng));
                return;
            }
        }
    });
    return found.filter(function (b) { return b.count > 0; }).sort(function (a, b) { return b.count - a.count; });
}

/// a 4 or 6 character grid square's center, or null
function gridCenter(g) {
    var m = /^([A-R]{2})([0-9]{2})([A-X]{2})?$/.exec(String(g).trim().toUpperCase());
    if (!m) return null;
    var c = function (s, i) { return s.charCodeAt(i); };
    var lng = (c(m[1], 0) - 65) * 20 + (c(m[2], 0) - 48) * 2 - 180;
    var lat = (c(m[1], 1) - 65) * 10 + (c(m[2], 1) - 48) - 90;
    if (m[3]) return { lat: lat + (c(m[3], 1) - 65) / 24 + 1 / 48, lng: lng + (c(m[3], 0) - 65) / 12 + 1 / 24 };
    return { lat: lat + 0.5, lng: lng + 1 };
}

/// as HamClock shows it: 4:05, or 2h05 from an hour up
function countdown(seconds) {
    var s = Math.max(0, Math.round(seconds)), pad = function (n) { return (n < 10 ? '0' : '') + n; };
    return s >= 3600 ? Math.floor(s / 3600) + 'h' + pad(Math.floor(s / 60) % 60) : Math.floor(s / 60) + ':' + pad(s % 60);
}

function compass(az) {
    return ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][Math.round(az / 45) % 8];
}

module.exports = { spaceWeather: spaceWeather, xrayClass: xrayClass, activations: activations, grid: grid,
                   bandSpots: bandSpots, gridCenter: gridCenter, countdown: countdown, compass: compass };
