# Checks the app's drag-when-zoomed script (HamClockViewController.swift) in Chromium with touch: pinched in, a
# one-finger drag moves the view and is not a tap; at normal size touches are unchanged. Not run by CI (no browser
# there). Needs Playwright: pip install playwright && playwright install chromium
#   python3 ios/test/pinch_pan_test.py ios/HamClock/UI/HamClockViewController.swift
import re, sys
from playwright.sync_api import sync_playwright
swift = open(sys.argv[1]).read()
snippet = re.search(r"\(function \(\) \{\n.*?\}\)\(\);", swift, re.S).group(0)
html = """<html><head><meta name=viewport content='width=device-width, initial-scale=1.0, maximum-scale=5.0, user-scalable=yes'>
<style>body{margin:0} #hamclock-cvs{touch-action: pinch-zoom; display:block; width:100vw; height:100vh}</style></head>
<body><canvas id='hamclock-cvs'></canvas><script>
window.log=[]; var c=document.getElementById('hamclock-cvs');
['pointerdown','pointerup','pointercancel'].forEach(t=>c.addEventListener(t,e=>{log.push(t); e.preventDefault();}));
</script></body></html>"""
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_context(viewport={'width': 400, 'height': 800}, has_touch=True, is_mobile=True).new_page()
    pg.set_content(html); pg.evaluate(snippet)
    cdp = pg.context.new_cdp_session(pg)
    def drag():
        pg.evaluate("log.length=0")
        pts = [(300, 400), (280, 380), (240, 340), (200, 300), (160, 260)]
        cdp.send('Input.dispatchTouchEvent', {'type': 'touchStart', 'touchPoints': [{'x': pts[0][0], 'y': pts[0][1]}]})
        for x, y in pts[1:]:
            cdp.send('Input.dispatchTouchEvent', {'type': 'touchMove', 'touchPoints': [{'x': x, 'y': y}]}); pg.wait_for_timeout(30)
        cdp.send('Input.dispatchTouchEvent', {'type': 'touchEnd', 'touchPoints': []}); pg.wait_for_timeout(200)
        return pg.evaluate("[visualViewport.scale, Math.round(visualViewport.pageLeft), Math.round(visualViewport.pageTop), c.style.touchAction, log.join(' ')]")
    def tap(x, y):
        pg.evaluate("log.length=0")
        for t, pts in (('touchStart', [{'x': x, 'y': y}]), ('touchEnd', [])):
            cdp.send('Input.dispatchTouchEvent', {'type': t, 'touchPoints': pts})
        pg.wait_for_timeout(200); return pg.evaluate("log.join(' ')")
    ok = True
    r = drag(); print('normal size, drag:', r); ok &= r[1] == 0 and r[2] == 0 and r[3] == 'pinch-zoom' and 'pointerup' in r[4]
    cdp.send('Emulation.setPageScaleFactor', {'pageScaleFactor': 2}); pg.wait_for_timeout(300)
    r = drag(); print('zoomed in, drag:  ', r); ok &= r[0] == 2 and (r[1] > 0 or r[2] > 0) and 'pinch-zoom' in r[3] and 'pan' in r[3] and 'pointerup' not in r[4]
    t = tap(250, 250); print('zoomed in, tap:   ', t); ok &= 'pointerup' in t
    cdp.send('Emulation.setPageScaleFactor', {'pageScaleFactor': 1}); pg.wait_for_timeout(300)
    r = pg.evaluate("c.style.touchAction"); print('back to normal:   ', r); ok &= r == 'pinch-zoom'
    b.close()
print('PASS' if ok else 'FAIL'); sys.exit(0 if ok else 1)
