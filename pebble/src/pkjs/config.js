// The settings page in the Pebble phone app: a small page of its own, since pebble-clay (last updated 2022) does
// not support the new watches. Saving closes it with the settings as JSON, which index.js reads.

var NAMES = ['Satellite Scope', 'Next Passes', 'Space Weather', 'HF Band Conditions', 'On The Air', 'Live Spots'];

function esc(s) {
    return String(s).replace(/&/g, '&amp;').replace(/"/g, '&quot;').replace(/</g, '&lt;');
}

/// the page, filled in with the current settings
function page(s) {
    var boxes = NAMES.map(function (name, i) {
        return '<label><input type="checkbox" id="s' + i + '"' + (s.screens[i] !== false ? ' checked' : '') + '> ' +
            name + '</label>';
    }).join('');
    return '<!DOCTYPE html><html><head><meta charset="utf-8">' +
        '<meta name="viewport" content="width=device-width,initial-scale=1"><title>HamClock</title><style>' +
        'body{font:16px -apple-system,Roboto,sans-serif;background:#111;color:#eee;margin:0;padding:16px}' +
        'h1{font-size:22px}h2{font-size:15px;color:#9c9;margin:22px 0 6px;text-transform:uppercase}' +
        'label{display:block;padding:8px 0}input[type=text]{width:100%;box-sizing:border-box;font-size:16px;' +
        'padding:8px;background:#222;color:#eee;border:1px solid #555;border-radius:6px}p{color:#999;font-size:13px}' +
        'button{margin-top:24px;width:100%;padding:12px;font-size:18px;background:#2a6;color:#fff;border:0;' +
        'border-radius:8px}</style></head><body><h1>HamClock</h1>' +
        '<h2>Screens</h2>' + boxes +
        '<h2>Satellites</h2><input type="text" id="sats" value="' + esc(s.satellites) + '">' +
        '<p>Names as in HamClock\'s satellite list, separated by commas, such as ISS, SO-50, RS-44, AO-91.</p>' +
        '<h2>Grid square</h2><input type="text" id="grid" maxlength="6" placeholder="From the phone" value="' +
        esc(s.grid) + '"><p>Leave empty to use the phone\'s location. Live Spots sends the first four characters ' +
        'to HamClock\'s data server.</p>' +
        '<h2>Data server</h2><input type="text" id="server" value="' + esc(s.server) + '">' +
        '<button id="save">Save</button><script>' +
        'document.getElementById("save").onclick=function(){var s={screens:[],' +
        'satellites:document.getElementById("sats").value,grid:document.getElementById("grid").value.trim(),' +
        'server:document.getElementById("server").value.trim()};for(var i=0;i<6;i++)' +
        's.screens.push(document.getElementById("s"+i).checked);' +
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
    ['satellites', 'grid', 'server'].forEach(function (k) { if (typeof got[k] === 'string') s[k] = got[k]; });
    if (!/^https?:\/\//.test(s.server)) s.server = current.server;
    return s;
}

module.exports = { page: page, answer: answer };
