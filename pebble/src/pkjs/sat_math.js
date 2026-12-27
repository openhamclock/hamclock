// Where a satellite is and when it passes: HamClock's own orbit code (ESPHamClock/P13.cpp, Plan13 by G3RUH,
// C++ by Mark VandeWettering) and the Apple Watch app's pass finder (ios/Watch/Shared/hc_passes.cpp), in
// JavaScript for the phone. Times are seconds since 1970 UTC, angles degrees. P13 uses floats; doubles here
// differ from HamClock by far less than the orbits' own error.

var RE = 6378.137, FL = 1 / 298.257224, GM = 3.986e5, J2 = 1.08263e-3;
var YM = 365.25, YT = 365.2421874, WW = 2 * Math.PI / YT, WE = 2 * Math.PI + WW, W0 = WE / 86400;
var YG = 2014, G0 = 99.5828;
var RAD = Math.PI / 180;

function fnday(y, m, d) {
    if (m < 3) { m += 12; y--; }
    return Math.floor(y * YM) + Math.floor((m + 1) * 30.6) + d - 428;
}

var EPOCH_DN = fnday(1970, 1, 1);           // P13 day number of 1970-01-01

function observer(lat, lng) {
    var la = lat * RAD, lo = lng * RAD;
    var U = [Math.cos(la) * Math.cos(lo), Math.cos(la) * Math.sin(lo), Math.sin(la)];
    var E = [-Math.sin(lo), Math.cos(lo), 0];
    var N = [-Math.sin(la) * Math.cos(lo), -Math.sin(la) * Math.sin(lo), Math.cos(la)];
    var RP = RE * (1 - FL), XX = RE * RE, ZZ = RP * RP;
    var D = Math.sqrt(XX * Math.cos(la) * Math.cos(la) + ZZ * Math.sin(la) * Math.sin(la));
    var Rx = XX / D, Rz = ZZ / D;
    var O = [Rx * U[0], Rx * U[1], Rz * U[2]];
    return { U: U, E: E, N: N, O: O };
}

function field(line, a, b) { return parseFloat(line.substring(a, b)); }

/// a satellite from its two TLE lines
function Satellite(l1, l2) {
    var YE = parseInt(l1.substring(18, 20), 10);
    YE += YE < 58 ? 2000 : 1900;
    var TE = field(l1, 20, 32);
    this.M2 = field(l1, 33, 43) * RAD;
    this.IN = field(l2, 8, 16) * RAD;
    this.RA = field(l2, 17, 25) * RAD;
    this.EC = field(l2, 26, 33) / 1e7;
    this.WP = field(l2, 34, 42) * RAD;
    this.MA = field(l2, 43, 51) * RAD;
    this.MM = 2 * Math.PI * field(l2, 52, 63);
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

/// when the orbit was measured
Satellite.prototype.epoch = function () {
    return (this.DE - EPOCH_DN + this.TE) * 86400;
};

/// geocentric position, km, at the given time
Satellite.prototype.position = function (when) {
    var days = when / 86400, DN = EPOCH_DN + Math.floor(days), TN = days - Math.floor(days);
    var TEG = this.DE - fnday(YG, 1, 0) + this.TE;
    var GHAE = G0 * RAD + TEG * WE;
    var T = (DN - this.DE) + (TN - this.TE);
    var DT = this.DC * T / 2, KD = 1 + 4 * DT, KDP = 1 - 7 * DT;
    var M = this.MA + this.MM * T * (1 - 3 * DT);
    M -= Math.trunc(M / (2 * Math.PI)) * 2 * Math.PI;
    var EA = M, C_EA, S_EA, DNOM;
    for (var i = 0; i < 50; i++) {
        C_EA = Math.cos(EA); S_EA = Math.sin(EA);
        DNOM = 1 - this.EC * C_EA;
        var D = (EA - this.EC * S_EA - M) / DNOM;
        EA -= D;
        if (Math.abs(D) < 1e-5) break;
    }
    var A = this.A0 * KD, B = this.B0 * KD;
    var Sx = A * (C_EA - this.EC), Sy = B * S_EA;
    var AP = this.WP + this.WD * T * KDP, CW = Math.cos(AP), SW = Math.sin(AP);
    var RAAN = this.RA + this.QD * T * KDP, CQ = Math.cos(RAAN), SQ = Math.sin(RAAN);
    var CI = Math.cos(this.IN), SI = Math.sin(this.IN);
    var SAT = [Sx * (CW * CQ - SW * CI * SQ) + Sy * (-SW * CQ - CW * CI * SQ),
               Sx * (CW * SQ + SW * CI * CQ) + Sy * (-SW * SQ + CW * CI * CQ),
               Sx * (SW * SI) + Sy * (CW * SI)];
    var GHAA = GHAE + WE * T, CG = Math.cos(-GHAA), SG = Math.sin(-GHAA);
    return [SAT[0] * CG - SAT[1] * SG, SAT[0] * SG + SAT[1] * CG, SAT[2]];
};

/// elevation and azimuth from the observer, with HamClock's refraction
Satellite.prototype.look = function (obs, when) {
    var S = this.position(when);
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

var MIN_EL = -0.4, STEP = 30, DAY = 86400;  // SAT_MIN_EL in HamClock.h; search step, seconds

/// The pass under way at from, else the next one; null if there is none within the given days.
/// rise or set is null if it is up without a rise in the day before, or a set in the search time.
function nextPass(sat, obs, from, days) {
    var end = from + days * DAY;
    // twice, because the refraction has a very narrow spike near -5.1 degrees
    function up(t) { return sat.look(obs, t).el >= MIN_EL && sat.look(obs, t + 1).el >= MIN_EL; }
    function change(a, b) {                 // when it changes between a and b, to half a second
        var atA = up(a);
        while (b - a > 0.5) {
            var mid = (a + b) / 2;
            if (up(mid) === atA) a = mid; else b = mid;
        }
        return b;
    }
    var t, rise = null, set = null, start = from;
    if (up(from)) {
        for (t = from - STEP; t > from - DAY && rise === null; t -= STEP)
            if (!up(t)) rise = start = change(t, t + STEP);
    } else {
        t = from + STEP;
        while (!up(t)) {
            t += STEP;
            if (t > end) return null;
        }
        rise = start = change(t - STEP, t);
    }
    var stop = end;
    for (t = Math.max(start, from) + STEP; t < end + STEP && set === null; t += STEP)
        if (!up(t)) set = stop = change(t - STEP, t);

    // highest point: the best of 100 steps, then the best of 100 smaller ones around it
    var peak = start, peakEl = -90, a = start, b = stop;
    for (var round = 0; round < 2; round++) {
        var dt = (b - a) / 100;
        for (var i = 0; i <= 100; i++) {
            var el = sat.look(obs, a + i * dt).el;
            if (el > peakEl) { peakEl = el; peak = a + i * dt; }
        }
        a = Math.max(start, peak - dt);
        b = Math.min(stop, peak + dt);
    }
    return { rise: rise, set: set, start: start, stop: stop, peak: peak, peakEl: peakEl,
             riseAz: sat.look(obs, start).az, setAz: sat.look(obs, stop).az };
}

/// passes that end after from and begin within the given days, as Passes.swift
function passes(sat, obs, from, days) {
    var found = [], end = from + days * DAY, p;
    while (from < end && (p = nextPass(sat, obs, from, (end - from) / DAY))) {
        found.push(p);
        if (p.set === null) break;
        from = p.set + 60;
    }
    return found;
}

/// name, line1, line2 for each satellite in esats.txt
function parseSatellites(text) {
    var lines = text.split(/\r?\n/), found = [];
    for (var i = 0; i + 2 < lines.length; i++) {
        if (lines[i + 1].indexOf('1 ') === 0 && lines[i + 2].indexOf('2 ') === 0 &&
            lines[i + 1].length >= 68 && lines[i + 2].length >= 68)
            found.push({ name: lines[i].trim(), line1: lines[i + 1], line2: lines[i + 2] });
    }
    return found;
}

module.exports = { Satellite: Satellite, observer: observer, nextPass: nextPass, passes: passes,
                   parseSatellites: parseSatellites };
