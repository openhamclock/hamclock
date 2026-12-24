"""The browser build as a test target: devserver.py and a browser (Playwright) showing its page."""
import os, signal, socket, subprocess, sys, time

from hamclock_targets import Backend, MissingBuild, Target, eeprom_text, free_port, hctest, wait_ready

BOOTED = 'Starting Arduino loop()'


def wait_port(port, timeout=15):
    t0 = time.time()
    while time.time() - t0 < timeout:
        try:
            socket.create_connection(('127.0.0.1', port), 0.5).close()
            return
        except OSError:
            time.sleep(0.1)
    raise RuntimeError('nothing listening on port %d after %d s' % (port, timeout))


class DevServer:
    """devserver.py on free ports, its output to a log file"""

    def __init__(self, script, log_path, args=(), rest=True, wrapper=None):
        script = os.path.abspath(script)
        self.port = free_port()
        self.rest_port = free_port() if rest else 0
        self.log_path = log_path
        cmd = [sys.executable, '-u'] + (list(wrapper) if wrapper else []) + [
            script, '--port', str(self.port), '--rest-port', str(self.rest_port)] + list(args)
        os.makedirs(os.path.dirname(log_path) or '.', exist_ok=True)
        self.log = open(log_path, 'w')
        self.proc = subprocess.Popen(cmd, cwd=os.path.dirname(os.path.abspath(script)),
                                     stdout=self.log, stderr=subprocess.STDOUT,
                                     stdin=subprocess.DEVNULL, start_new_session=True)
        try:
            wait_port(self.port)
        except RuntimeError:
            out = self.output()
            self.stop()
            raise RuntimeError('devserver.py did not start: ' + out[-2000:]) from None

    @property
    def url(self):
        return 'http://localhost:%d' % self.port

    def output(self):
        self.log.flush()
        with open(self.log_path, errors='replace') as f:
            return f.read()

    def stop(self):
        if self.proc.poll() is None:
            try:
                os.killpg(self.proc.pid, signal.SIGTERM)
                self.proc.wait(10)
            except (ProcessLookupError, subprocess.TimeoutExpired):
                try:
                    os.killpg(self.proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
        self.log.close()


class WasmTarget(Target):
    name = 'wasm'

    def __init__(self, build_dir, outdir, settings=None, backend=None, devserver_args=(),
                 browser='chromium', headed=False, boot_timeout=180):
        self.build_dir, self.outdir = os.path.abspath(build_dir), outdir
        self.settings = settings or {}
        self.backend = backend or Backend()
        self.devserver_args = list(devserver_args)
        self.browser_name, self.headed, self.boot_timeout = browser, headed, boot_timeout
        self.ds = self.pw = self.browser = self.page = None
        self.page_log_path = os.path.join(outdir, 'page.log')

    def start(self):
        if not os.path.isfile(os.path.join(self.build_dir, 'hamclock.wasm')):
            raise MissingBuild('no browser build in %s (wasm/build_all.sh 800x480, or see --build)'
                               % self.build_dir)
        from playwright.sync_api import sync_playwright
        os.makedirs(self.outdir, exist_ok=True)
        # no /xhttp/: it reaches outside services (hams.at); the backend is the mock one
        self.ds = DevServer(os.path.join(self.build_dir, 'devserver.py'),
                            os.path.join(self.outdir, 'devserver.log'),
                            ['--backend-url', self.backend.url, '--no-xhttp'] + self.devserver_args)
        self.pw = sync_playwright().start()
        self.browser = getattr(self.pw, self.browser_name).launch(headless=not self.headed)
        ctx = self.browser.new_context(viewport={'width': 1000, 'height': 640})
        self.page = ctx.new_page()
        self.page_log = open(self.page_log_path, 'w')
        self.page.on('console', lambda m: self.page_log.write(m.text + '\n'))
        self.page.on('pageerror', lambda e: self.page_log.write('PAGE ERROR: %s\n' % e))

        # first load makes HamClock's folder; then put the settings file in it and start again
        self.page.goto(self.ds.url + '/')
        self.page.wait_for_function('typeof running !== "undefined" && running', timeout=60000)
        self.page.wait_for_timeout(3000)        # past its own first write of the settings file
        self.page.evaluate('''(text) => new Promise((res) => {
            FS.writeFile('/home/web_user/.hamclock/eeprom', text); saveFS(() => res()); })''',
                           eeprom_text(self.settings))
        with self.page.expect_console_message(lambda m: BOOTED in m.text, timeout=self.boot_timeout * 1000):
            self.page.goto(self.ds.url + '/?args=-k')
        self.hc = hctest.HamClock('http://127.0.0.1:%d' % self.ds.rest_port)
        wait_ready(self.hc)

    def pump(self, ms=50):
        """let Playwright deliver the page's console lines to page.log"""
        if self.page:
            self.page.wait_for_timeout(ms)
            self.page_log.flush()

    def page_screenshot(self, path):
        """the whole browser page (HamClock's own capture is screenshot())"""
        self.page.screenshot(path=path)

    def stop(self):
        try:
            self.pump()
        except Exception:
            pass
        for f in (lambda: self.browser.close(), lambda: self.pw.stop(), lambda: self.page_log.close()):
            try:
                f()
            except Exception:
                pass
        if self.ds:
            self.ds.stop()
        self.backend.stop()

    def logs(self):
        self.pump()
        out = {'page.log': self.page_log_path}
        if self.ds:
            out['devserver.log'] = self.ds.log_path
        return out
