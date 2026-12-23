"""Check that the packed HamClock.exe can run devserver.py the way launcher.py does:
python test_app.py path\\to\\HamClock.exe 800x480"""
import os, subprocess, sys, threading, urllib.request

exe, size = os.path.abspath(sys.argv[1]), sys.argv[2]
folder = os.path.join(os.path.dirname(exe), '_internal', size)
proc = subprocess.Popen([exe, '--devserver', os.path.join(folder, 'devserver.py'), '--port', '8123',
                         '--exit-on-stdin-close', '--launcher'], cwd=folder, stdin=subprocess.PIPE,
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8')
threading.Timer(60, proc.kill).start()      # so a hang fails instead of waiting forever
line = proc.stdout.readline()
assert line.startswith('HamClock: http://localhost:8123/'), line + proc.stdout.read()
with urllib.request.urlopen('http://localhost:8123/hamclock.wasm') as r:
    assert r.headers['Cross-Origin-Opener-Policy'] == 'same-origin'
    assert r.read(4) == b'\0asm'
proc.stdin.close()
out = proc.stdout.read()
assert proc.wait() == 0 and 'Stopped' in out, out
print('ok')
os._exit(0)
