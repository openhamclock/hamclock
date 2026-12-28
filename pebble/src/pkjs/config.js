// The settings page in the Pebble phone app: a small page of its own, since pebble-clay (last updated 2022) does
// not support the new watches. Saving closes it with the settings as JSON, which index.js reads.

var NAMES = ['Satellite Scope', 'Next Passes', 'Space Weather', 'HF Band Conditions', 'On The Air', 'Live Spots'];

var DEFAULT_ORDER = [0, 1, 2, 3, 4, 5];
var APP_VERSION = require('../../package.json').version;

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
    var gridPlaceholder = phoneGrid ? esc(phoneGrid) + ' (From the phone)' : 'From the phone';
    var rows = order.map(function (i) {
        return '<div class="row" data-i="' + i + '"><label><input type="checkbox" id="s' + i + '"' +
            (s.screens[i] !== false ? ' checked' : '') + '> ' + NAMES[i] + '</label>' +
            '<span class="drag" aria-label="Drag to reorder">&#9776;</span></div>';
    }).join('');
    return '<!DOCTYPE html><html><head><meta charset="utf-8">' +
        '<meta name="viewport" content="width=device-width,initial-scale=1"><title>HamClock</title><style>' +
        'body{font:16px -apple-system,Roboto,sans-serif;background:#111;color:#eee;margin:0;padding:16px 16px 88px}' +
        'h1{font-size:22px}h2{font-size:15px;color:#9c9;margin:22px 0 6px;text-transform:uppercase}' +
        '.row{position:relative;display:flex;align-items:center;justify-content:space-between;padding:4px 0;border-radius:6px;background:#111}' +
        '.row.dragging{z-index:2;background:#232;outline:1px solid #4a6;box-shadow:0 6px 18px rgba(0,0,0,.6)}' +
        'label{flex:1;padding:10px 0}.drag{padding:8px 14px;font-size:20px;color:#888;cursor:grab;' +
        'touch-action:none;user-select:none;-webkit-user-select:none}' +
        'input[type=text]{width:100%;box-sizing:border-box;font-size:16px;' +
        'padding:8px;background:#222;color:#eee;border:1px solid #555;border-radius:6px}p{color:#999;font-size:13px}' +
        '.footer{position:fixed;left:0;right:0;bottom:0;padding:12px 16px;background:rgba(17,17,17,.94);border-top:1px solid #2a2a2a}' +
        '#save{width:100%;padding:12px;font-size:18px;background:#444;color:#ccc;border:0;border-radius:8px}' +
        '#save.dirty{background:#2a6;color:#fff}</style></head><body><h1>HamClock</h1>' +
        '<h2>Screens</h2><div id="list">' + rows + '</div>' +
        '<p>Drag &#9776; to reorder.</p>' +
        '<h2>Satellites</h2><input type="text" id="sats" value="' + esc(s.satellites) + '">' +
        '<p>Names as in HamClock\'s satellite list, separated by commas, such as ISS, SO-50, RS-44, AO-91.</p>' +
        '<h2>Grid square</h2><input type="text" id="grid" maxlength="6" placeholder="' + gridPlaceholder + '" value="' +
        esc(s.grid) + '"><p>Leave empty to use the phone\'s location. Live Spots sends the first four characters ' +
        'to HamClock\'s data server.</p>' +
        '<h2>Data server</h2><input type="text" id="server" value="' + esc(s.server) + '">' +
        '<p>Hostname (and optional :port), e.g. ohb.hamclock.app or 192.168.1.5:8080. Tries HTTPS, then HTTP.</p>' +
        '<p style="text-align:center;margin-top:16px">Version ' + esc(APP_VERSION) + '</p>' +
        '<div class="footer"><button id="save">Send</button></div><script>' +
        'var list=document.getElementById("list"),drag=null,grabY=0,slotTop=0;' +
        'function flip(move){var rs=list.querySelectorAll(".row"),ys=[];' +
        'for(var i=0;i<rs.length;i++)ys.push(rs[i].getBoundingClientRect().top);' +
        'drag.style.transform="";move();' +
        'slotTop=drag.getBoundingClientRect().top;' +
        'for(var j=0;j<rs.length;j++){if(rs[j]===drag)continue;' +
        'var dy=ys[j]-rs[j].getBoundingClientRect().top;if(!dy)continue;' +
        'rs[j].style.transition="none";rs[j].style.transform="translateY("+dy+"px)";rs[j].offsetHeight;' +
        'rs[j].style.transition="transform 160ms ease";rs[j].style.transform="";}}' +
        'list.addEventListener("pointerdown",function(e){var h=e.target.closest(".drag");if(!h)return;' +
        'drag=h.closest(".row");slotTop=drag.getBoundingClientRect().top;grabY=e.clientY-slotTop;' +
        'drag.style.transition="none";drag.classList.add("dragging");h.setPointerCapture(e.pointerId);e.preventDefault();});' +
        'list.addEventListener("pointermove",function(e){if(!drag)return;' +
        'var rs=list.querySelectorAll(".row"),target=null;' +
        'for(var i=0;i<rs.length;i++){var r=rs[i];if(r===drag)continue;var b=r.getBoundingClientRect();' +
        'if(e.clientY<b.top+b.height/2){target=r;break;}}' +
        'var cur=drag.nextElementSibling;' +
        'if((target&&target!==cur)||(!target&&cur))flip(function(){target?list.insertBefore(drag,target):list.appendChild(drag);});' +
        'drag.style.transform="translateY("+Math.round(e.clientY-grabY-slotTop)+"px) scale(1.02)";});' +
        'function endDrag(){if(!drag)return;var d=drag;drag=null;' +
        'd.style.transition="transform 160ms ease";d.style.transform="";' +
        'setTimeout(function(){d.classList.remove("dragging");d.style.transition="";},160);syncDirty();}' +
        'list.addEventListener("pointerup",endDrag);list.addEventListener("pointercancel",endDrag);' +
        'function read(){var s={screens:[],order:[],' +
        'satellites:document.getElementById("sats").value,grid:document.getElementById("grid").value.trim(),' +
        'server:document.getElementById("server").value.trim()};' +
        'var rs=list.querySelectorAll(".row");for(var i=0;i<rs.length;i++){' +
        'var id=parseInt(rs[i].getAttribute("data-i"),10);s.order.push(id);s.screens[id]=document.getElementById("s"+id).checked;}' +
        'return s;}' +
        'var btn=document.getElementById("save"),initial=JSON.stringify(read());' +
        'function syncDirty(){btn.classList.toggle("dirty",JSON.stringify(read())!==initial);}' +
        'document.addEventListener("input",syncDirty);document.addEventListener("change",syncDirty);' +
        'btn.onclick=function(){var s=read();' +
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
