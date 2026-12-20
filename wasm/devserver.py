#!/usr/bin/env python3
"""Development server for the HamClock WebAssembly build.

  python3 devserver.py [--port 8000] [--bind 127.0.0.1]
                       [--backend-url URL | --backend-dir DIR]
                       [--xhttp-allow HOST ...] [--no-xhttp] [--allow-host NAME:PORT ...]
                       [--tcp-allow HOST:PORT ...] [--no-tcp] [--adif LOGFILE]

Serves this directory with the cross-origin isolation headers that SharedArrayBuffer (and so
HamClock's threads) require, plus same-origin routes for the page:

/ohb/...    HamClock's backend. --backend-url proxies to a real backend (default
            http://ohb.hamclock.app), turning X-HamClock-UA back into User-Agent so the backend's
            statistics still work. --backend-dir serves static files instead (a mock or local tree).

/xhttp/HOST/PATH
            https://HOST/PATH for third-party APIs HamClock fetches that don't allow cross-origin
            requests: by default only hams.at and meshtastic.liamcottle.net (add more with
            --xhttp-allow). The Authorization header, which carries a hams.at API key, is passed
            on; X-HamClock-UA becomes User-Agent. Only this page can use it: requests must carry
            X-HamClock-Proxy, which other websites can't send without the browser asking first,
            and their Host must be this server (--allow-host adds names), which defeats DNS
            rebinding. Nothing about the request is logged except host, path and status.

/tcp/...    a relay for the TCP connections browsers can't make: HamAlert, DX clusters and
            APRS-IS. The page opens a connection with POST /tcp/open, writes with POST /tcp/send,
            and one GET /tcp/poll at a time collects what has arrived on all its connections.
            Connections go to public addresses on port 23 or 1024 and up; --tcp-allow adds others,
            such as rigctld on this machine. Same page-only checks as /xhttp. Connections close
            when the page stops polling for a minute (it was closed or reloaded). Only host, port,
            byte counts and why a connection ended are logged, never what was sent, so logins
            and passwords stay out of the log.

/events     a Server-Sent Events stream each open page keeps connected, so the page can tell
            when this server has stopped and say so. On Ctrl-C or SIGTERM the server sends each
            page a "stopped" event before it exits; if it vanishes without one, the page notices
            the connection drop instead. The log notes pages connecting and disconnecting. On
            connecting, a page is told which hamclock.wasm this server has (so a tab left open
            across a size change reloads itself) and whether to send HamClock's output to /log.

/log        with --show-hamclock-log, the page sends what HamClock prints and it appears here
            prefixed "HC: ", as the native HamClock's output would. The launcher uses this.

/adif       with --adif, your logging program's ADIF log, the one file this server will hand out
            besides its own folder. The file is checked every 2 seconds; once a change has
            settled (unchanged for 3 s) /events tells the page, at most every 30 s, and the page
            fetches it here and HamClock loads it, as native HamClock watches the file named in
            its Setup. The page reports the outcome to /adif-result and it appears here as an
            "ADIF:" line. Same page-only checks as /xhttp. The launcher can change the file while
            running by writing "adif PATH" (or just "adif" for none) to this server's input.

Listens on 127.0.0.1 only unless --bind says otherwise. Browsers only run the page from
localhost or over HTTPS anyway, so other machines can't use a plain-HTTP server like this one.
"""
import argparse, http.server, ipaddress, json, os, re, select, signal, socket, sys, threading, time, \
    urllib.parse, urllib.request, urllib.error

ap = argparse.ArgumentParser(description='HamClock WebAssembly development server')
ap.add_argument('--port', type=int, default=8000)
ap.add_argument('--bind', default='127.0.0.1', help='address to listen on (default 127.0.0.1)')
ap.add_argument('--backend-dir', help='serve /ohb from this directory instead of proxying')
ap.add_argument('--backend-url', help='backend to proxy /ohb to (default http://ohb.hamclock.app)')
ap.add_argument('--xhttp-allow', action='append', default=[], metavar='HOST',
                help='also allow /xhttp/HOST/... (default: hams.at, meshtastic.liamcottle.net)')
ap.add_argument('--no-xhttp', action='store_true', help='turn the /xhttp/ proxy off')
ap.add_argument('--xhttp-upstream', action='append', default=[], metavar='HOST=URL',
                help='send /xhttp/HOST/... to URL instead of https://HOST (testing, mirrors)')
ap.add_argument('--allow-host', action='append', default=[], metavar='NAME:PORT',
                help='extra Host header values to accept on /xhttp/ and /tcp/, eg when using --bind')
ap.add_argument('--tcp-allow', action='append', default=[], metavar='HOST:PORT',
                help='also let /tcp/ reach HOST:PORT, even a private address or port under 1024')
ap.add_argument('--no-tcp', action='store_true', help='turn the /tcp/ relay off')
ap.add_argument('--tcp-upstream', action='append', default=[], metavar='HOST:PORT=ADDR:PORT',
                help='connect /tcp/ requests for HOST:PORT to ADDR:PORT instead (testing)')
ap.add_argument('--adif', metavar='LOGFILE',
                help="your logging program's ADIF log: HamClock loads it, and again when it changes")
ap.add_argument('--show-hamclock-log', action='store_true',
                help="print HamClock's own output, sent by the page, prefixed HC:")
ap.add_argument('--exit-on-stdin-close', action='store_true',
                help='stop cleanly when standard input closes (for a launcher running this)')
ap.add_argument('--launcher', action='store_true',
                help='started by launcher.py: tell the page, so its notices say to restart from there')
args = ap.parse_args()

HERE = os.path.dirname(os.path.abspath(__file__))
XHTTP_HOSTS = set() if args.no_xhttp else \
    {'hams.at', 'meshtastic.liamcottle.net'} | {h.lower() for h in args.xhttp_allow}
XHTTP_UPSTREAM = dict(u.split('=', 1) for u in args.xhttp_upstream)
OUR_HOSTS = {f'{n}:{args.port}' for n in ('localhost', '127.0.0.1', '[::1]')} | set(args.allow_host)
if args.port == 80:
    OUR_HOSTS |= {'localhost', '127.0.0.1', '[::1]'}
TCP_ALLOW = {a.lower() for a in args.tcp_allow}
TCP_UPSTREAM = {k.lower(): v for k, v in (u.split('=', 1) for u in args.tcp_upstream)}


MAX_FETCH_BYTES = 32 << 20        # cap upstream response size


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise urllib.error.HTTPError(
            req.full_url, code, f'redirect to {newurl} blocked', headers, fp)


_OPENER = urllib.request.build_opener(_NoRedirect)


def fetch(url, headers, data=None):
    """GET/POST url without following redirects; upstream HTTP errors are passed through."""
    try:
        req = urllib.request.Request(url, data=data, headers=headers)
        with _OPENER.open(req, timeout=30) as r:
            return r.status, r.headers, r.read(MAX_FETCH_BYTES)
    except urllib.error.HTTPError as e:
        return e.code, e.headers, e.read(MAX_FETCH_BYTES) if e.fp else b''


# ------------------------------------------------------------------------------------------------
# TCP relay

TCP_MAX_PER_PAGE = 8                # open connections one page may have
TCP_MAX_UNREAD = 1 << 20            # bytes held for a page before giving up on the connection
TCP_PAGE_GONE = 60                  # seconds without a poll before a page's connections close
TCP_POLL_MAX = 25                   # longest a poll waits for data, seconds

tcp_cond = threading.Condition()    # guards everything below; notified when data or EOF arrives
tcp_conns = {}                      # id -> TCPConn
tcp_seen = {}                       # page session id -> time of its last poll or open
tcp_next_id = 1


def ago(t0):
    s = int(time.time() - t0)
    return f'{s // 3600}h{s // 60 % 60:02d}m' if s >= 3600 else f'{s // 60}m{s % 60:02d}s'


class TCPConn:
    def __init__(self, cid, sid, sock, name):
        self.id, self.sid, self.sock, self.name = cid, sid, sock, name
        self.buf = bytearray()
        self.eof = False            # no more data will arrive
        self.done = False           # logged and forgotten
        self.t0 = time.time()
        self.n_in = self.n_out = 0

    def finish(self, why):
        """close and log once; caller holds tcp_cond"""
        if self.done:
            return
        self.done = self.eof = True
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.sock.close()
        sys.stderr.write(f'TCP #{self.id} {self.name} {why} after {ago(self.t0)}, '
                         f'{self.n_in} bytes in, {self.n_out} out\n')
        tcp_cond.notify_all()

    def reader(self):
        why = 'closed by server'
        while True:
            try:
                data = self.sock.recv(65536)
            except OSError as e:
                why = f'lost: {e.strerror or e}'
                data = b''
            with tcp_cond:
                if self.done:
                    return
                if not data:
                    break
                self.buf += data
                self.n_in += len(data)
                if len(self.buf) > TCP_MAX_UNREAD:
                    why = 'closed: page stopped reading'
                    break
                tcp_cond.notify_all()
        with tcp_cond:
            self.finish(why)    # the page's next poll gets what's left in buf, then the EOF


def tcp_reaper():
    while True:
        time.sleep(10)
        now = time.time()
        with tcp_cond:
            for c in list(tcp_conns.values()):
                if now - tcp_seen.get(c.sid, c.t0) > TCP_PAGE_GONE:
                    c.finish('closed: page went away')
                    del tcp_conns[c.id]
            active_sids = {c.sid for c in tcp_conns.values()}
            for s in [k for k, ts in tcp_seen.items() if now - ts > TCP_PAGE_GONE and k not in active_sids]:
                del tcp_seen[s]


def tcp_destination(host, port):
    """return ((family, sockaddr), None) where host:port may go, else (None, why)"""
    key = f'{host}:{port}'
    if key in TCP_UPSTREAM:
        a, _, p = TCP_UPSTREAM[key].rpartition(':')
        return (socket.AF_INET6 if ':' in a else socket.AF_INET, (a.strip('[]'), int(p))), None
    if not re.fullmatch(r'[a-z0-9.-]{1,253}|\[[0-9a-f:.]+\]', host) or not 0 < port < 65536:
        return None, 'bad host or port'
    allowed = key in TCP_ALLOW
    if port < 1024 and port != 23 and not allowed:
        return None, f'port {port} is not allowed (see --tcp-allow)'
    try:
        infos = socket.getaddrinfo(host.strip('[]'), port, type=socket.SOCK_STREAM)
    except OSError:
        return None, f'{host} not found'
    for fam, _, _, _, sa in infos:
        # connect to the address checked here, so DNS can't switch it to a private one later
        if allowed or ipaddress.ip_address(sa[0].split('%')[0]).is_global:
            return (fam, sa), None
    return None, f'{host} is a private or local address (see --tcp-allow)'


if not args.no_tcp:
    threading.Thread(target=tcp_reaper, daemon=True).start()


def build_id():
    """identifies the hamclock.wasm being served, so a tab left open across a change reloads"""
    try:
        st = os.stat(os.path.join(HERE, 'hamclock.wasm'))
        return f'{st.st_size}-{st.st_mtime_ns}'
    except OSError:
        return ''


# pages connected to /events, and set once this server is stopping
events_lock = threading.Lock()
events_open = 0
stopping = threading.Event()

# --adif: the log file, and what the pages were last told about it. adif_version counts changes so
# each /events connection knows when to send an update.
ADIF_MAX = 64 << 20                     # HamClock's limit for an uploaded log
ADIF_CHECK = 2                          # look at the file this often, seconds
ADIF_SETTLE = 3                         # a change counts once the file stays the same this long
ADIF_MIN_GAP = 30                       # and pages are told at most this often
adif_lock = threading.Lock()
adif_path = ''
adif_state = None                       # {'name', 'sig'} or {'name', 'error'}; None: no log
adif_version = 0

def adif_set_path(path):
    """watch path from now on ('' for none)"""
    global adif_path, adif_state, adif_version
    path = os.path.abspath(os.path.expanduser(path)) if path else ''
    with adif_lock:
        if path == adif_path:
            return
        adif_path = path
        adif_state = None
        adif_version += 1
    sys.stderr.write(f'ADIF: watching {path}\n' if path else 'ADIF: no log file\n')

def adif_look(path):
    """('size-mtime', '') for the file as it is now, or ('', why it can't be used)"""
    try:
        st = os.stat(path)
    except FileNotFoundError:
        return '', 'file not found'
    except OSError as e:
        return '', adif_os_error(e)
    if not os.path.isfile(path):
        return '', 'not a file'
    if st.st_size > ADIF_MAX:
        return '', 'over 64 MB'
    try:
        with open(path, 'rb') as f:
            f.read(1)
    except OSError as e:
        return '', adif_os_error(e)
    return f'{st.st_size}-{st.st_mtime_ns}', ''

def adif_os_error(e):
    why = e.strerror or str(e)
    if sys.platform == 'darwin' and isinstance(e, PermissionError):
        why += ' (macOS may need to allow Python to read that folder: System Settings, ' \
               'Privacy & Security, Files and Folders)'
    return why

def adif_watcher():
    """tell pages about the log once a change has settled, at most every ADIF_MIN_GAP seconds"""
    global adif_state, adif_version
    seen, seen_at, told_at, path_was = None, 0, 0, None
    while not stopping.wait(ADIF_CHECK):
        with adif_lock:
            path = adif_path
        if path != path_was:                    # a new file: tell pages as soon as it settles
            seen, told_at, path_was = None, 0, path
        if not path:
            continue
        now = time.time()
        look = adif_look(path)
        if look != seen:
            seen, seen_at = look, now
            continue
        name = os.path.basename(path)
        new = {'name': name, 'sig': look[0]} if look[0] else {'name': name, 'error': look[1]}
        with adif_lock:
            if path != adif_path or new == adif_state:
                continue
            if now - seen_at < ADIF_SETTLE or now - told_at < ADIF_MIN_GAP:
                continue
            adif_state = new
            adif_version += 1
        told_at = now
        if look[1]:
            sys.stderr.write(f'ADIF: can not use {path}: {look[1]}\n')
        else:
            sys.stderr.write(f'ADIF: {name} is new or changed ({look[0].split("-")[0]} bytes); '
                             f'telling the page\n')

class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        super().__init__(*a, directory=HERE, **kw)

    def end_headers(self):
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()

    def log_request(self, code='-', size='-'):
        # the TCP, PAGE, HC and ADIF lines say more, and polls would fill the log every 20 seconds
        quiet = self.path.startswith('/tcp/') or self.path in ('/events', '/log', '/adif', '/adif-result')
        if not (quiet and str(code).startswith('2')):
            super().log_request(code, size)

    def guess_type(self, path):
        return 'application/wasm' if path.endswith('.wasm') else super().guess_type(path)

    def do_OPTIONS(self):
        # a preflight means another website is trying to use the proxies: never allow it
        self.send_error(403, 'cross-origin requests are not allowed')

    def do_GET(self):
        if self.path == '/events':
            return self.events()
        if self.path.startswith('/ohb/'):
            return self.backend(self.path[len('/ohb'):])
        if self.path.startswith('/xhttp/'):
            return self.xhttp(self.path[len('/xhttp/'):])
        if self.path.startswith('/tcp/'):
            return self.tcp('GET')
        if self.path == '/adif':
            return self.adif_file()
        return super().do_GET()

    def do_POST(self):
        if self.path.startswith('/ohb/'):
            return self.backend(self.path[len('/ohb'):], post=True)
        if self.path.startswith('/tcp/'):
            return self.tcp('POST')
        if self.path == '/log':
            return self.page_log()
        if self.path == '/adif-result':
            return self.adif_result()
        self.send_error(405)

    def reply(self, status, hdrs, data):
        self.send_response(status)
        # X-2Z-lengths splits the day and night images in each VOACAP map reply
        for k in ('Content-Type', 'Last-Modified', 'X-2Z-lengths'):
            if hdrs is not None and hdrs.get(k):
                self.send_header(k, hdrs[k])
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def backend(self, sub, post=False):
        ua = self.headers.get('X-HamClock-UA', '')
        sys.stderr.write(f'BACKEND {"POST " if post else ""}{sub}  ua={"yes" if ua else "no"}\n')
        why = self.not_our_page()
        if why:
            return self.send_error(403, why)
        if post:
            n = min(int(self.headers.get('Content-Length') or 0), 1 << 20)
            body = self.rfile.read(n) if n > 0 else b''
        else:
            body = None
        if args.backend_dir:
            if post:
                return self.send_error(405)
            base = os.path.realpath(args.backend_dir)
            fn = os.path.realpath(os.path.join(base, sub.split('?')[0].lstrip('/')))
            if os.path.commonpath([base, fn]) == base and os.path.isfile(fn):
                with open(fn, 'rb') as f:
                    return self.reply(200, {'Content-Type': 'application/octet-stream'}, f.read())
            return self.send_error(404)
        headers = {'User-Agent': ua or 'HamClock-wasm'}
        if self.headers.get('If-Modified-Since'):
            headers['If-Modified-Since'] = self.headers['If-Modified-Since']
        if post and self.headers.get('Content-Type'):
            headers['Content-Type'] = self.headers['Content-Type']
        try:
            self.reply(*fetch((args.backend_url or 'http://ohb.hamclock.app').rstrip('/') + sub,
                              headers, data=body))
        except Exception as e:
            self.send_error(502, str(e))

    def not_our_page(self):
        """why this request may not use the proxies, or None if it comes from our page"""
        if not self.headers.get('X-HamClock-Proxy'):
            return 'missing X-HamClock-Proxy'
        if self.headers.get('Host', '') not in OUR_HOSTS:
            return f'Host {self.headers.get("Host")!r} is not this server (see --allow-host)'
        if self.headers.get('Origin') and self.headers['Origin'] != 'http://' + self.headers['Host']:
            return 'cross-origin request'
        if self.headers.get('Sec-Fetch-Site', 'same-origin') != 'same-origin':
            return 'cross-site request'
        return None

    def text(self, status, msg, data=None):
        body = data if data is not None else (msg + '\n').encode()
        self.send_response(status, msg if data is None else None)
        self.send_header('Content-Type', 'application/octet-stream' if data is not None else 'text/plain')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def xhttp(self, hostpath):
        # only this page may use the proxy
        why = self.not_our_page()
        host, _, rest = hostpath.partition('/')
        host = host.lower()
        if not why and host not in XHTTP_HOSTS:
            why = f'{host} is not allowed (see --xhttp-allow)'
        if why:
            sys.stderr.write(f'XHTTP refused {host or "?"}: {why}\n')
            return self.send_error(403, why)

        headers = {'User-Agent': self.headers.get('X-HamClock-UA') or 'HamClock-wasm',
                   'Accept': self.headers.get('Accept', '*/*')}
        if self.headers.get('Authorization'):
            headers['Authorization'] = self.headers['Authorization']
        url = XHTTP_UPSTREAM.get(host, 'https://' + host).rstrip('/') + '/' + rest
        try:
            status, hdrs, data = fetch(url, headers)
        except Exception as e:
            sys.stderr.write(f'XHTTP {host}/{rest.split("?")[0]} failed: {e}\n')
            return self.send_error(502, str(e))
        sys.stderr.write(f'XHTTP {host}/{rest.split("?")[0]} -> {status}, {len(data)} bytes'
                         f'{", with Authorization" if "Authorization" in headers else ""}\n')
        self.reply(status, hdrs, data)

    def page_log(self):
        """print lines of HamClock's output sent by the page"""
        n = min(int(self.headers.get('Content-Length') or 0), 1 << 20)
        body = self.rfile.read(n)
        if self.not_our_page():
            return self.text(403, 'not from the HamClock page')
        if args.show_hamclock_log:
            for line in body.decode('utf-8', 'replace').splitlines():
                sys.stderr.write(f'HC: {line}\n')
        self.send_response(204)
        self.end_headers()

    def adif_file(self):
        """the --adif log, as it is now; the page fetches it when /events says it changed"""
        why = self.not_our_page()
        if why:
            return self.send_error(403, why)
        with adif_lock:
            path = adif_path
        if not path:
            return self.send_error(404, 'no ADIF log (see --adif)')
        sig, why = adif_look(path)
        if why:
            return self.send_error(404, why)
        try:
            with open(path, 'rb') as f:
                data = f.read(ADIF_MAX + 1)
        except OSError as e:
            return self.send_error(404, adif_os_error(e))
        if adif_look(path)[0] != sig or len(data) > ADIF_MAX:
            return self.send_error(503, 'the log changed while being read')   # the page retries
        sys.stderr.write(f'ADIF: page fetched {os.path.basename(path)} ({len(data)} bytes)\n')
        self.send_response(200)
        self.send_header('Content-Type', 'application/octet-stream')
        self.send_header('Content-Length', str(len(data)))
        self.send_header('X-ADIF-Sig', sig)
        self.end_headers()
        self.wfile.write(data)

    def adif_result(self):
        """the page says how HamClock took the log: 'ok n_good n_bad' or 'error why'"""
        n = min(int(self.headers.get('Content-Length') or 0), 4096)
        body = self.rfile.read(n).decode('utf-8', 'replace').strip()
        if self.not_our_page():
            return self.text(403, 'not from the HamClock page')
        with adif_lock:
            name = os.path.basename(adif_path) or 'log'
        m = re.fullmatch(r'ok (\d+) (\d+)', body)
        if m:
            good, bad = int(m.group(1)), int(m.group(2))
            sys.stderr.write(f'ADIF: loaded {good:,} QSOs from {name}' +
                             (f', skipped {bad:,} unusable\n' if bad else '\n'))
        else:
            sys.stderr.write(f'ADIF: {name} not loaded: {re.sub(r"^error ", "", body)}\n')
        self.send_response(204)
        self.end_headers()

    def events(self):
        """keep a page's status stream open until it disconnects or this server stops"""
        global events_open
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.end_headers()
        with events_lock:
            events_open += 1
            n = events_open
        sys.stderr.write(f'PAGE connected ({n} open)\n')
        try:
            config = json.dumps({'log': args.show_hamclock_log, 'build': build_id(),
                                 'launcher': args.launcher})
            self.wfile.write(b'retry: 2000\n: hello\n\n')      # reconnect every 2 s when lost
            self.wfile.write(f'event: config\ndata: {config}\n\n'.encode())
            last = time.time()
            told = -1                                           # adif_version this page knows
            while True:
                with adif_lock:
                    version, state = adif_version, adif_state
                if version != told:
                    told = version
                    if state:
                        self.wfile.write(f'event: adif\ndata: {json.dumps(state)}\n\n'.encode())
                if stopping.wait(1):
                    self.wfile.write(b'event: stopped\ndata: \n\n')
                    break
                # pages never send on this connection, so anything readable is the tab hanging up
                if select.select([self.connection], [], [], 0)[0] and \
                        not self.connection.recv(1, socket.MSG_PEEK):
                    break
                if time.time() - last >= 15:
                    self.wfile.write(b': keepalive\n\n')        # keeps proxies from timing out
                    last = time.time()
        except OSError:
            pass
        finally:
            with events_lock:
                events_open -= 1
                n = events_open
            if not stopping.is_set():
                sys.stderr.write(f'PAGE disconnected ({n} open)\n')

    def tcp(self, method):
        global tcp_next_id
        url = urllib.parse.urlsplit(self.path)
        op = url.path[len('/tcp/'):]
        q = dict(urllib.parse.parse_qsl(url.query))
        sid = q.get('s', '')
        why = 'the relay is off (--no-tcp)' if args.no_tcp else self.not_our_page()
        if not why and not re.fullmatch(r'[0-9a-f]{8,64}', sid):
            why = 'bad session'
        if not why and (op, method) not in (('open', 'POST'), ('send', 'POST'), ('close', 'POST'),
                                            ('poll', 'GET')):
            why = f'no {method} /tcp/{op}'
        if why:
            sys.stderr.write(f'TCP refused /tcp/{op}: {why}\n')
            return self.text(403, why)
        body = self.rfile.read(min(int(self.headers.get('Content-Length') or 0), 65536)) \
            if method == 'POST' else b''

        if op == 'open':
            try:
                port = int(q.get('port') or 0)
            except ValueError:
                return self.text(400, 'bad port')
            host = q.get('host', '').lower()
            with tcp_cond:
                tcp_seen[sid] = time.time()
                n = sum(1 for c in tcp_conns.values() if c.sid == sid)
            dest, why = tcp_destination(host, port) if n < TCP_MAX_PER_PAGE \
                else (None, f'more than {TCP_MAX_PER_PAGE} connections')
            if not dest:
                sys.stderr.write(f'TCP refused {host}:{port}: {why}\n')
                return self.text(403, why)
            try:
                sock = socket.socket(dest[0], socket.SOCK_STREAM)
                sock.settimeout(10)
                sock.connect(dest[1])
                sock.settimeout(None)
            except OSError as e:
                why = e.strerror or str(e) or 'timed out'
                sys.stderr.write(f'TCP {host}:{port} failed: {why}\n')
                return self.text(502, why)
            with tcp_cond:
                c = TCPConn(tcp_next_id, sid, sock, f'{host}:{port}')
                tcp_next_id += 1
                tcp_conns[c.id] = c
            via = f' via {dest[1][0]}:{dest[1][1]}' if f'{host}:{port}' in TCP_UPSTREAM else ''
            sys.stderr.write(f'TCP #{c.id} {c.name} open{via}\n')
            threading.Thread(target=c.reader, daemon=True).start()
            return self.text(200, 'OK', str(c.id).encode())

        try:
            cid = int(q.get('id') or 0)
        except ValueError:
            return self.text(400, 'bad id')
        if op == 'send':
            with tcp_cond:
                c = tcp_conns.get(cid)
                if not c or c.sid != sid or c.eof:
                    return self.text(410, 'not connected')
            try:
                if not select.select([], [c.sock], [], 10)[1]:
                    raise TimeoutError('send timed out')
                c.sock.sendall(body)
            except OSError as e:
                with tcp_cond:
                    c.finish(f'lost: {e.strerror or e}')
                return self.text(410, 'not connected')
            with tcp_cond:
                c.n_out += len(body)
            return self.text(200, 'OK', b'')

        if op == 'close':
            with tcp_cond:
                c = tcp_conns.get(cid)
                if c and c.sid == sid:
                    c.finish('closed by HamClock')
                    del tcp_conns[cid]
            return self.text(200, 'OK', b'')

        # poll: wait until something arrives on any of this page's connections, then return it all
        # as frames of "ID LENGTH EOF\n" followed by LENGTH bytes, EOF being 1 once the connection
        # has ended and this is the last of its data. ids lists the connections the page thinks are
        # open; any this server doesn't have (it restarted, or reaped them) are reported ended.
        try:
            wait_ms = int(q.get('wait') or 0)
        except ValueError:
            return self.text(400, 'bad wait')
        wait = min(max(wait_ms, 0), TCP_POLL_MAX * 1000) / 1000
        ids = {int(i) for i in q.get('ids', '').split(',') if i.isdigit()}
        out = bytearray()
        with tcp_cond:
            tcp_seen[sid] = time.time()
            for i in ids:
                c = tcp_conns.get(i)
                if not c or c.sid != sid:
                    out += f'{i} 0 1\n'.encode()
            deadline = time.time() + wait
            while True:
                ready = [c for c in tcp_conns.values() if c.sid == sid and (c.buf or c.eof)]
                left = deadline - time.time()
                if ready or out or left <= 0:
                    break
                tcp_cond.wait(left)
            for c in ready:
                out += f'{c.id} {len(c.buf)} {int(c.eof)}\n'.encode() + c.buf
                c.buf = bytearray()
                if c.eof:
                    del tcp_conns[c.id]
            tcp_seen[sid] = time.time()
        return self.text(200, 'OK', bytes(out))


def stop_now(*_):
    raise KeyboardInterrupt

try:
    server = http.server.ThreadingHTTPServer((args.bind, args.port), Handler)
except OSError as e:
    print(f'Can not listen on port {args.port}: {e.strerror or e}.\n'
          f'Is another HamClock still running? Stop it, or use --port.', flush=True)
    sys.exit(1)
for sig in ('SIGTERM', 'SIGHUP'):           # a signal from a launcher, or the terminal closing
    if hasattr(signal, sig):
        signal.signal(getattr(signal, sig), stop_now)
if args.exit_on_stdin_close:
    # a launcher stops us by closing our input: works the same on every system, and if the launcher
    # dies, so do we, instead of keeping the port busy
    # it may also change the ADIF log while running, with a line "adif PATH" ("adif" for none)
    def watch_stdin():
        for line in sys.stdin.buffer:
            cmd, _, rest = line.decode('utf-8', 'replace').strip().partition(' ')
            if cmd == 'adif':
                adif_set_path(rest.strip())
        server.shutdown()
    threading.Thread(target=watch_stdin, daemon=True).start()
if args.adif:
    adif_set_path(args.adif)
threading.Thread(target=adif_watcher, daemon=True).start()
print(f'HamClock: http://localhost:{args.port}/   (listening on {args.bind}:{args.port})', flush=True)
try:
    server.serve_forever()
except KeyboardInterrupt:
    pass
finally:
    # tell open pages before exiting, so they can say the server stopped rather than vanished
    stopping.set()
    with events_lock:
        n = events_open
    if n:
        time.sleep(0.5)
    print(f'\nStopped' + (f'; told {n} open page{"s" if n != 1 else ""}' if n else ''), flush=True)
