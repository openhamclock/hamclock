// The settings page in the Pebble phone app: a small page of its own, since pebble-clay (last updated 2022) does
// not support the new watches. Saving closes it with the settings as JSON, which index.js reads.

var NAMES = ['Satellite Scope', 'Next Passes', 'Space Weather', 'HF Band Conditions', 'On The Air', 'Live Spots'];

var DEFAULT_ORDER = [0, 1, 2, 3, 4, 5];

function esc(s) {
    return String(s).replace(/&/g, '&amp;').replace(/"/g, '&quot;').replace(/</g, '&lt;');
}

function serverCandidates(raw) {
    var s = String(raw || '').trim();
    if (!s) return ['https://ohb.hamclock.app/ham/HamClock/'];
    if (/^https?:\/\//i.test(s)) {
        if (!/^https?:\/\/[^/]+\//.test(s)) s = s.replace(/\/?$/, '/ham/HamClock/');
        else s = s.replace(/\/?$/, '/');
        return [s];
    }
    // Reject non-http(s) schemes such as javascript:
    if (/^[a-z][a-z0-9+.-]*:/i.test(s) && !/^[^/:]+:\d+(\/|$)/.test(s)) return [];
    if (s.indexOf('/') < 0) s += '/ham/HamClock/';
    else s = s.replace(/\/?$/, '/');
    return ['https://' + s, 'http://' + s];
}

function normalizeOrder(order) {
    var out = [], seen = {};
    if (Array.isArray(order)) {
        order.forEach(function (n) {
            n = Number(n);
            if (n >= 0 && n < 6 && n === Math.floor(n) && !seen[n]) { seen[n] = true; out.push(n); }
        });
    }
    DEFAULT_ORDER.forEach(function (n) { if (!seen[n]) out.push(n); });
    return out;
}

/// the page, filled in with the current settings (and optional grid from phone GPS)
function page(s, phoneGrid) {
    var order = normalizeOrder(s.order);
    var gridPlaceholder = phoneGrid ? 'From the phone (' + esc(phoneGrid) + ')' : 'From the phone';
    var rows = order.map(function (i) {
        return '<div class="row" data-i="' + i + '"><label><input type="checkbox" id="s' + i + '"' +
            (s.screens[i] !== false ? ' checked' : '') + '> ' + NAMES[i] + '</label>' +
            '<span class="drag" aria-label="Drag to reorder">&#9776;</span></div>';
    }).join('');
    return '<!DOCTYPE html><html><head><meta charset="utf-8">' +
        '<meta name="viewport" content="width=device-width,initial-scale=1"><title>HamClock</title><style>' +
        'body{font:16px -apple-system,Roboto,sans-serif;background:#111;color:#eee;margin:0;padding:16px}' +
        'h1{font-size:22px}h2{font-size:15px;color:#9c9;margin:22px 0 6px;text-transform:uppercase}' +
        '.row{display:flex;align-items:center;justify-content:space-between;padding:4px 0;border-radius:6px}' +
        '.row.dragging{background:#232;outline:1px solid #4a6}' +
        'label{flex:1;padding:10px 0}.drag{padding:8px 14px;font-size:20px;color:#888;cursor:grab;' +
        'touch-action:none;user-select:none;-webkit-user-select:none}' +
        'input[type=text]{width:100%;box-sizing:border-box;font-size:16px;' +
        'padding:8px;background:#222;color:#eee;border:1px solid #555;border-radius:6px}p{color:#999;font-size:13px}' +
        '#save{margin-top:24px;width:100%;padding:12px;font-size:18px;background:#2a6;color:#fff;border:0;' +
        'border-radius:8px}</style></head><body><h1>HamClock</h1>' +
        '<h2>Screens</h2><div id="list">' + rows + '</div>' +
        '<p>Drag &#9776; to reorder.</p>' +
        '<h2>Satellites</h2><input type="text" id="sats" value="' + esc(s.satellites) + '">' +
        '<p>Names as in HamClock\'s satellite list, separated by commas, such as ISS, SO-50, RS-44, AO-91.</p>' +
        '<h2>Grid square</h2><input type="text" id="grid" maxlength="6" placeholder="' + gridPlaceholder + '" value="' +
        esc(s.grid) + '"><p>Leave empty to use the phone\'s location. Live Spots sends the first four characters ' +
        'to HamClock\'s data server.</p>' +
        '<h2>Data server</h2><input type="text" id="server" value="' + esc(s.server) + '">' +
        '<p>Hostname (and optional :port), e.g. ohb.hamclock.app or 192.168.1.5:8080. Tries HTTPS, then HTTP.</p>' +
        '<button id="save">Save</button><script>' +
        'var list=document.getElementById("list"),drag=null;' +
        'list.addEventListener("pointerdown",function(e){var h=e.target.closest(".drag");if(!h)return;' +
        'drag=h.closest(".row");drag.classList.add("dragging");h.setPointerCapture(e.pointerId);e.preventDefault();});' +
        'list.addEventListener("pointermove",function(e){if(!drag)return;var rs=list.querySelectorAll(".row");' +
        'for(var i=0;i<rs.length;i++){var r=rs[i];if(r===drag)continue;var b=r.getBoundingClientRect();' +
        'if(e.clientY<b.top+b.height/2){list.insertBefore(drag,r);return;}}list.appendChild(drag);});' +
        'function endDrag(){if(drag){drag.classList.remove("dragging");drag=null;}}' +
        'list.addEventListener("pointerup",endDrag);list.addEventListener("pointercancel",endDrag);' +
        'document.getElementById("save").onclick=function(){var s={screens:[],order:[],' +
        'satellites:document.getElementById("sats").value,grid:document.getElementById("grid").value.trim(),' +
        'server:document.getElementById("server").value.trim()};' +
        'var rs=list.querySelectorAll(".row");for(var i=0;i<rs.length;i++){' +
        'var id=parseInt(rs[i].getAttribute("data-i"),10);s.order.push(id);s.screens[id]=document.getElementById("s"+id).checked;}' +
        // the phone app closes the page at pebblejs://close; the SDK's emulator passes a return_to address instead
        'var m=/[?&]return_to=([^&]*)/.exec(location.search);' +
        'location.href=(m?decodeURIComponent(m[1]):"pebblejs://close#")+encodeURIComponent(JSON.stringify(s));};' +
        '</script></body></html>';
}

/// the settings from the page's answer, or null if it was closed without saving
function answer(response, current) {
    var got;
    try { got = JSON.parse(decodeURIComponent(response)); } catch (e) { return null; }
    if (!got || typeof got !== 'object') return null;
    var s = {};
    for (var k in current) s[k] = current[k];
    if (Array.isArray(got.screens) && got.screens.length === 6) s.screens = got.screens.map(Boolean);
    if (Array.isArray(got.order)) s.order = normalizeOrder(got.order);
    ['satellites', 'grid', 'server'].forEach(function (k) { if (typeof got[k] === 'string') s[k] = got[k]; });
    if (!serverCandidates(s.server).length) s.server = current.server;
    return s;
}

module.exports = { page: page, answer: answer, normalizeOrder: normalizeOrder, serverCandidates: serverCandidates };
