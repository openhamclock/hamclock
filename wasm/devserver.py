#!/usr/bin/env python3
"""Development server for the HamClock WebAssembly build.

  python3 devserver.py [--port 8000] [--bind 127.0.0.1]
                       [--backend-url URL | --backend-dir DIR]
                       [--xhttp-allow HOST ...] [--no-xhttp] [--allow-host NAME:PORT ...]
                       [--tcp-allow HOST:PORT ...] [--no-tcp]

Serves this directory with the cross-origin isolation headers that SharedArrayBuffer (and so
HamClock's threads) require, plus five same-origin routes for the page:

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
            Connections go to public addresses on port 23 or 1024 and up, and to this computer
            and your own network only on the usual ports of rigctld (4532), rotctld (4533), flrig
            (12345) and gpsd (2947), as set in HamClock's Setup; --tcp-allow adds others, such as
            one of those on another port, or a DX cluster node on your network. Same page-only
            checks as /xhttp. Connections close
            when the page stops polling for a minute (it was closed or reloaded). Only host, port,
            byte counts and why a connection ended are logged, never what was sent, so logins
            and passwords stay out of the log.

/udp/...    UDP for HamClock's DX Cluster pane, which can listen for spots that WSJT-X, JTDX and
            some loggers send as UDP packets, on a port or a multicast group, as set in its Setup
            (Cluster? Yes, UDP? Yes). The page opens a socket with POST /udp/open (port, and group
            for multicast), collects what arrives with GET /udp/next (a long poll; each packet
            comes as a 4-byte length, the sender's IPv4 address, then the packet) and closes it
            with POST /udp/close. A plain port takes packets from this computer only unless
            --udp-lan (the launcher's Local Devices); a multicast group is joined for the whole
            network, as natively. Same page-only checks as /tcp/; sockets close when the page
            stops polling for a minute. Packets are never logged.

/events     a Server-Sent Events stream each open page keeps connected, so the page can tell
            when this server has stopped and say so. On Ctrl-C or SIGTERM the server sends each
            page a "stopped" event before it exits; if it vanishes without one, the page notices
            the connection drop instead. The log notes pages connecting and disconnecting. On
            connecting, a page is told which hamclock.wasm this server has (so a tab left open
            across a size change reloads itself) and whether to send HamClock's output to /log.

/log        with --show-hamclock-log, the page sends what HamClock prints and it appears here
            prefixed "HC: ", as the native HamClock's output would. The launcher uses this.

RESTful API: HamClock's own web server (the commands and pages such as adif.html that other
programs use, port 8080 natively) can't listen in a browser, so this server listens for it on
--rest-port (8080 unless 0 turns it off, on 127.0.0.1 unless --rest-bind says otherwise). Each
request is queued; HamClock collects it from its own threads with a long poll to /rest/next, runs
it with its unchanged server code, and returns the reply with /rest/reply, which goes back to
whoever asked. /rest/info tells the page the port. Requests get 503 while no HamClock page is open.

HamClock's upload pages (adif.html, parks.html, antennas.html) and the commands they use are also
passed to HamClock from this server's own address, so the page can show them in its overlay; a
page from another port can't load there, because this page requires COEP of every frame. The
launcher asks for one by writing "open adif.html" to this server's input; the page gets it as an
"open" event on /events.

Listens on 127.0.0.1 only unless --bind says otherwise. Browsers only run the page from
localhost or over HTTPS anyway, so other machines can't use a plain-HTTP server like this one.
"""
import argparse, errno, http.client, http.server, ipaddress, json, os, re, select, signal, socket, socketserver, \
    struct, sys, threading, time, urllib.parse, urllib.request, urllib.error
from collections import deque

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
ap.add_argument('--no-udp', action='store_true', help="turn /udp/ off (the DX Cluster pane's UDP spots)")
ap.add_argument('--udp-lan', action='store_true',
                help='take UDP spots on a plain port from other computers too, not only this one')
ap.add_argument('--tcp-upstream', action='append', default=[], metavar='HOST:PORT=ADDR:PORT',
                help='connect /tcp/ requests for HOST:PORT to ADDR:PORT instead (testing)')
ap.add_argument('--rest-port', type=int, default=8080, metavar='PORT',
                help="port for HamClock's RESTful API, as -e sets natively (default 8080, 0: off)")
ap.add_argument('--rest-bind', default='127.0.0.1', metavar='ADDR',
                help='address for the RESTful port (default 127.0.0.1: this computer only)')
ap.add_argument('--show-hamclock-log', action='store_true',
                help="print HamClock's own output, sent by the page, prefixed HC:")
ap.add_argument('--exit-on-stdin-close', action='store_true',
                help='stop cleanly when standard input closes (for a launcher running this)')
ap.add_argument('--keep-screen-on', action='store_true',
                help="ask the HamClock tab to keep the screen on while it's showing (Screen Wake Lock)")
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
# rigctld, rotctld, flrig, gpsd: reached on this computer and the local network on these ports
LOCAL_DEVICE_PORTS = {4532: 'rigctld', 4533: 'rotctld', 12345: 'flrig', 2947: 'gpsd'}
CGNAT = ipaddress.ip_network('100.64.0.0/10')   # also local: carrier-grade NAT, VPNs such as Tailscale
TCP_UPSTREAM = {k.lower(): v for k, v in (u.split('=', 1) for u in args.tcp_upstream)}


MAX_FETCH_BYTES = 32 << 20        # cap upstream response size


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise urllib.error.HTTPError(
            req.full_url, code, f'redirect to {newurl} blocked', headers, fp)


def _create_connection_v4(address, timeout=socket._GLOBAL_DEFAULT_TIMEOUT, source_address=None):
    """socket.create_connection, but over IPv4 first: as usual (IPv6 included) if the host has no
    IPv4 address or none answers within 5 s. Native HamClock reaches its backend over IPv4 only, and
    keeps the address the backend saw (its Remote_Addr reply header, shown as Public IP) in 16
    characters, which an IPv6 address doesn't fit."""
    host, port = address[:2]
    t = timeout if isinstance(timeout, (int, float)) else socket.getdefaulttimeout()
    try:
        addrs = [a[4][:2] for a in socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_STREAM)]
    except socket.gaierror:
        addrs = []
    for addr in dict.fromkeys(addrs):
        try:
            sock = socket.create_connection(addr, min(t or 5, 5), source_address)
            sock.settimeout(t)
            return sock
        except OSError:
            pass
    return socket.create_connection(address, timeout, source_address)


class _HTTPv4(http.client.HTTPConnection):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self._create_connection = _create_connection_v4


class _HTTPSv4(http.client.HTTPSConnection):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self._create_connection = _create_connection_v4


class _HTTPv4Handler(urllib.request.HTTPHandler):
    def http_open(self, req):
        return self.do_open(_HTTPv4, req)


class _HTTPSv4Handler(urllib.request.HTTPSHandler):
    def https_open(self, req):
        return self.do_open(_HTTPSv4, req, context=self._context)


_OPENER = urllib.request.build_opener(_NoRedirect)
_OPENER_V4 = urllib.request.build_opener(_NoRedirect, _HTTPv4Handler, _HTTPSv4Handler)


def fetch(url, headers, data=None, ipv4=False):
    """GET/POST url without following redirects; upstream HTTP errors are passed through.
    ipv4: connect over IPv4 when the host has an IPv4 address (for HamClock's backend)."""
    try:
        req = urllib.request.Request(url, data=data, headers=headers)
        with (_OPENER_V4 if ipv4 else _OPENER).open(req, timeout=30) as r:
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
        gone = {}
        with tcp_cond:
            for c in list(tcp_conns.values()):
                if now - tcp_seen.get(c.sid, c.t0) > TCP_PAGE_GONE:
                    c.finish('closed: page went away')
                    del tcp_conns[c.id]
                    gone.setdefault(c.sid, []).append(c.name)
            active_sids = {c.sid for c in tcp_conns.values()}
            for s in [k for k, ts in tcp_seen.items() if now - ts > TCP_PAGE_GONE and k not in active_sids]:
                del tcp_seen[s]
        for hosts in gone.values():
            # a closed tab, or one the browser paused (hidden, or the computer slept): if paused,
            # HamClock reconnects when it's back, and its first sends on the old ones get 410s
            sys.stderr.write(f'TCP: a HamClock tab stopped polling for {TCP_PAGE_GONE} s (closed, or '
                             f'paused by the browser), so its connections are closed: '
                             f'{", ".join(hosts)}\n')


def is_local(ip):
    """this computer or the local network, as far as a device such as rigctld can be"""
    return ip.is_loopback or (ip.is_private and not ip.is_link_local and not ip.is_unspecified) \
        or (ip.version == 4 and ip in CGNAT)


def how_to_allow(key):
    return (f"add {key} in the launcher's HamClock > Local Devices" if args.launcher
            else f'run devserver.py with --tcp-allow {key}')


refusals = {}                       # host:port -> [when last logged, refused since]
refusals_lock = threading.Lock()


def log_refusal(key, why):
    """HamClock retries a refused device every few seconds: say so once a minute, not every time"""
    now = time.time()
    with refusals_lock:
        last, n = refusals.get(key, (0, 0))
        if now - last < 60:
            refusals[key] = (last, n + 1)
            return
        refusals[key] = (now, 0)
    more = f' (refused {n} more times since)' if n else ''
    sys.stderr.write(f'TCP refused {key}: {why}{more}\n')


UDP_PAGE_GONE = 60                  # seconds without a poll before a page's UDP sockets close
UDP_MAX_QUEUE = 500                 # packets kept for a page that's slow to collect them
UDP_MAX_PER_PAGE = 4
udp_cond = threading.Condition()
udp_socks = {}                      # id -> UDPSock
udp_next_id = 1


class UDPSock:
    """one UDP socket listening for a page: packets queue here until the page's next /udp/next"""
    def __init__(self, id_, sid, sock, name):
        self.id, self.sid, self.sock, self.name = id_, sid, sock, name
        self.queue = deque()
        self.done = False
        self.polling = 0                # /udp/next requests waiting now
        self.seen = time.time()         # when the page last asked
        self.n_in = self.dropped = 0
        self.first_from = None

    def reader(self):
        self.sock.settimeout(1)         # to notice close() even where shutdown() doesn't wake recvfrom
        while True:
            try:
                data, src = self.sock.recvfrom(65535)
            except socket.timeout:
                if self.done:
                    return
                continue
            except OSError:
                break
            with udp_cond:
                if self.done:
                    return
                if self.first_from is None:
                    self.first_from = src[0]
                    sys.stderr.write(f'UDP #{self.id} {self.name}: first packet, from {src[0]}\n')
                if len(self.queue) >= UDP_MAX_QUEUE:
                    self.queue.popleft()
                    self.dropped += 1
                self.queue.append((src[0], data))
                self.n_in += 1
                udp_cond.notify_all()
        with udp_cond:
            self.close('closed')

    def close(self, why):
        """close and log once; caller holds udp_cond"""
        if self.done:
            return
        self.done = True
        # shutdown() first: on Linux, close() alone can leave the socket open, still taking the
        # port's packets, until the reader's recvfrom() returns (macOS releases it at once)
        for f in (lambda: self.sock.shutdown(socket.SHUT_RDWR), self.sock.close):
            try:
                f()
            except OSError:
                pass
        udp_socks.pop(self.id, None)
        udp_cond.notify_all()
        dropped = f', {self.dropped} dropped as the page fell behind' if self.dropped else ''
        sys.stderr.write(f'UDP #{self.id} {self.name} {why} ({self.n_in} packets{dropped})\n')


def udp_open(sid, port, group):
    """open a socket for a page: (UDPSock, None) or (None, (status, why))"""
    global udp_next_id
    if not 1024 <= port <= 65535:
        return None, (403, f'UDP port {port} is not allowed: use 1024 to 65535')
    if group:
        try:
            if not ipaddress.IPv4Address(group).is_multicast:
                raise ValueError
        except ValueError:
            return None, (400, f'{group} is not a multicast group (224.0.0.0 to 239.255.255.255)')
    with udp_cond:
        mine = [u for u in udp_socks.values() if u.sid == sid]
        for u in mine:
            if u.name.endswith(f':{port}') or u.name == f'port {port}':
                u.close('closed: opened again')         # HamClock reopening without closing first
        if len([u for u in udp_socks.values() if u.sid == sid]) >= UDP_MAX_PER_PAGE:
            return None, (429, f'more than {UDP_MAX_PER_PAGE} UDP sockets')
        # a page that went away (reloaded, closed) may still hold the port: let the new one have it
        for u in list(udp_socks.values()):
            if u.sid != sid and (u.name.endswith(f':{port}') or u.name == f'port {port}') \
                    and not u.polling and time.time() - u.seen > 3:
                u.close('closed: a newer HamClock tab took it over')
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        if hasattr(socket, 'SO_REUSEPORT'):             # as native HamClock does
            try:
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
            except OSError:
                pass
        if group:
            # shared with any other program listening to the same group, the point of multicast
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                s.bind((group, port))                   # as native HamClock does
            except OSError:
                s.bind(('', port))                      # where binding to a group isn't allowed
            s.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
                         struct.pack('4s4s', socket.inet_aton(group), socket.inet_aton('0.0.0.0')))
            name, where = f'multicast {group}:{port}', 'your network'
        else:
            s.bind(('0.0.0.0' if args.udp_lan else '127.0.0.1', port))
            name = f'port {port}'
            where = 'this computer and your network' if args.udp_lan else 'this computer only'
    except OSError as e:
        s.close()
        if e.errno == errno.EADDRINUSE:
            why = (f'UDP port {port} is in use by another program (GridTracker, JTAlert, or a native '
                   'HamClock?); to share WSJT-X with it, have both use a multicast group, such as '
                   '224.0.0.1, in WSJT-X and in HamClock\'s Setup')
        else:
            why = f'UDP {group + ":" if group else "port "}{port}: {e.strerror or e}'
        sys.stderr.write(why + '\n')
        return None, (409, why)
    with udp_cond:
        u = UDPSock(udp_next_id, sid, s, name)
        udp_next_id += 1
        udp_socks[u.id] = u
    sys.stderr.write(f'UDP #{u.id} {name} open, taking packets from {where}\n')
    threading.Thread(target=u.reader, daemon=True).start()
    return u, None


def udp_reaper():
    while True:
        time.sleep(10)
        with udp_cond:
            for u in list(udp_socks.values()):
                if not u.polling and time.time() - u.seen > UDP_PAGE_GONE:
                    u.close(f'closed: its HamClock tab stopped polling for {UDP_PAGE_GONE} s (closed, or '
                            'paused by the browser)')


def tcp_destinations(host, port):
    """return ([(family, sockaddr), ...], None): the addresses host:port may go to, in the system's
    order, else (None, why). The relay connects to these exact addresses, not the name again, so
    DNS can't switch it to another address after the check."""
    key = f'{host}:{port}'
    if key in TCP_UPSTREAM:
        a, _, p = TCP_UPSTREAM[key].rpartition(':')
        return [(socket.AF_INET6 if ':' in a else socket.AF_INET, (a.strip('[]'), int(p)))], None
    if not re.fullmatch(r'[a-z0-9.-]{1,253}|\[[0-9a-f:.]+\]', host) or not 0 < port < 65536:
        return None, 'bad host or port'
    try:
        infos = socket.getaddrinfo(host.strip('[]'), port, type=socket.SOCK_STREAM)
    except OSError:
        return None, f'{host} not found'
    local_seen, ok = False, []
    for fam, _, _, _, sa in infos:
        ip = ipaddress.ip_address(sa[0].split('%')[0])
        if (key in TCP_ALLOW or f'{ip}:{port}' in TCP_ALLOW or f'[{ip}]:{port}' in TCP_ALLOW
                or (ip.is_global and (port >= 1024 or port == 23))):
            ok.append((fam, sa))
        elif is_local(ip):
            local_seen = True
            if port in LOCAL_DEVICE_PORTS:
                ok.append((fam, sa))
    if ok:
        return list(dict.fromkeys(ok)), None
    if local_seen:
        return None, (f'{key} is on this computer or your network, where HamClock reaches only '
                      'rigctld, rotctld, flrig and gpsd on their usual ports (4532, 4533, 12345, '
                      f'2947); to allow it, {how_to_allow(key)}')
    if port < 1024 and port != 23:
        return None, f'port {port} is not allowed; to allow it, {how_to_allow(key)}'
    return None, f'{key} is not a public address; to allow it, {how_to_allow(key)}'


TCP_CONNECT_TIMEOUT = 10


def tcp_connect(dests):
    """connect to the first of dests that answers, in order: (sock, dest, failures before it), or
    (None, None, failures). A refused address moves on at once; the 10 s limit is shared, each
    address getting at most an even share of what's left, so one that doesn't answer leaves time
    for the next (localhost is often ::1 first, and a device may listen on 127.0.0.1 only)."""
    deadline, tried = time.monotonic() + TCP_CONNECT_TIMEOUT, []
    for i, (fam, sa) in enumerate(dests):
        left = deadline - time.monotonic()
        if left <= 0:
            break
        sock = socket.socket(fam, socket.SOCK_STREAM)
        try:
            sock.settimeout(left / (len(dests) - i))
            sock.connect(sa)
            sock.settimeout(None)
            return sock, (fam, sa), tried
        except OSError as e:
            sock.close()
            tried.append(f'{sa[0]}: {e.strerror or str(e) or "timed out"}')
    return None, None, tried


if not args.no_tcp:
    threading.Thread(target=tcp_reaper, daemon=True).start()
    threading.Thread(target=udp_reaper, daemon=True).start()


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

# HamClock's pages the page shows in its overlay when asked (the launcher's buttons), and the paths
# they and the commands they use are passed to HamClock on (see hamclock_page)
OPEN_PAGES = ('adif.html', 'parks.html', 'antennas.html')
HAMCLOCK_PAGE_PATHS = OPEN_PAGES + ('get_adif.txt', 'set_adif', 'get_parks.txt', 'set_parks',
                                    'get_antennas.txt', 'list_antennas.txt', 'set_antennas')
open_seq = 0                            # counts requests to show a page, under events_lock
open_page = ''
keep_awake = args.keep_screen_on        # tell pages to keep the screen on; the launcher can change it
awake_seq = 0                           # counts changes, under events_lock


def set_keep_awake(on):
    global keep_awake, awake_seq
    with events_lock:
        keep_awake = on
        awake_seq += 1
        n = events_open
    print(f"AWAKE: {'keeping' if on else 'not keeping'} the screen on"
          + ('' if n else ' (from when a HamClock tab opens)'), flush=True)


def ask_to_open(page):
    """ask open HamClock tabs to show one of HamClock's pages in their overlay"""
    global open_seq, open_page
    if page not in OPEN_PAGES:
        sys.stderr.write(f'OPEN: {page!r} is not one of {", ".join(OPEN_PAGES)}\n')
        return
    with events_lock:
        open_seq += 1
        open_page = page
        n = events_open
    if n:
        sys.stderr.write(f'OPEN: asked the HamClock tab to show {page}\n')
    else:
        sys.stderr.write(f'OPEN: no HamClock tab open to show {page}\n')   # the launcher opens one
stopping = threading.Event()

class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        super().__init__(*a, directory=HERE, **kw)

    def end_headers(self):
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()

    def log_request(self, code='-', size='-'):
        # the TCP, REST, PAGE and HC lines say more, and polls would fill the log every 20 seconds
        quiet = self.path.startswith(('/tcp/', '/rest/', '/udp/')) or self.path in ('/events', '/log') or \
            self.is_hamclock_page()
        # 410 on /tcp/: a connection already closed, such as after the browser paused the tab;
        # the TCP lines say so, and HamClock reconnects
        if not (quiet and (str(code).startswith('2') or (str(code) == '410' and self.path.startswith(('/tcp/', '/udp/'))))):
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
        if self.path.startswith('/udp/'):
            return self.udp('GET')
        if self.path.startswith('/rest/'):
            return self.rest_page('GET')
        if self.is_hamclock_page():
            return self.hamclock_page('GET')
        return super().do_GET()

    def do_POST(self):
        if self.path.startswith('/rest/'):
            return self.rest_page('POST')
        if self.is_hamclock_page():
            return self.hamclock_page('POST')
        if self.path.startswith('/ohb/'):
            return self.backend(self.path[len('/ohb'):], post=True)
        if self.path.startswith('/tcp/'):
            return self.tcp('POST')
        if self.path.startswith('/udp/'):
            return self.udp('POST')
        if self.path == '/log':
            return self.page_log()
        self.send_error(405)

    def reply(self, status, hdrs, data):
        self.send_response(status)
        # X-2Z-lengths splits the day and night images in each VOACAP map reply; Remote_Addr is
        # the public address the backend saw (this computer's), which HamClock shows as Public IP
        for k in ('Content-Type', 'Last-Modified', 'X-2Z-lengths', 'Remote_Addr'):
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
                              headers, data=body, ipv4=True))
        except Exception as e:
            self.send_error(502, str(e))

    def rest_page(self, method):
        """HamClock's side of the RESTful API: /rest/info, /rest/next (long poll), /rest/reply"""
        global rest_seen
        n = min(int(self.headers.get('Content-Length') or 0), REST_MAX_BODY + REST_MAX_HEAD)
        body = self.rfile.read(n) if method == 'POST' else b''
        why = self.not_our_page()
        if why:
            return self.text(403, why)
        path, _, query = self.path.partition('?')
        q = urllib.parse.parse_qs(query)
        if not args.rest_port:
            return self.text(404, 'no RESTful port (see --rest-port)')
        if method == 'GET' and path == '/rest/info':
            data = json.dumps({'port': args.rest_port}).encode()
            return self.text(200, '', data)
        if method == 'GET' and path == '/rest/next':
            wait = min(int((q.get('wait') or ['20000'])[0]), 25000) / 1000
            deadline = time.time() + wait
            with rest_cv:
                rest_seen = time.time()
                rest_waiting[0] += 1
                try:
                    while not rest_queue and not stopping.is_set():
                        left = deadline - time.time()
                        if left <= 0 or self.hung_up():
                            break
                        rest_cv.wait(min(left, 1))
                    if not rest_queue or self.hung_up():
                        # nothing yet, or the page went away mid-poll: don't take a request then
                        self.send_response(204)
                        self.end_headers()
                        return
                    rest_seen = time.time()
                    rid = rest_queue.pop(0)
                    req = rest_pending[rid]['req']
                finally:
                    rest_waiting[0] -= 1
            try:
                self.send_response(200)
                self.send_header('Content-Type', 'application/octet-stream')
                self.send_header('Content-Length', str(len(req)))
                self.send_header('X-Rest-Id', str(rid))
                self.end_headers()
                self.wfile.write(req)
                self.wfile.flush()
            except OSError:
                with rest_cv:                   # lost on the way: let the next poll have it
                    if rid in rest_pending:
                        rest_queue.insert(0, rid)
                        rest_cv.notify_all()
            return
        if method == 'POST' and path == '/rest/reply':
            rid = int((q.get('id') or ['0'])[0])
            with rest_cv:
                p = rest_pending.get(rid)
                if p:
                    p['reply'] = body
                    p['done'].set()
            self.send_response(204 if p else 404)
            self.end_headers()
            return
        self.text(404, 'no such /rest/ route')

    def hung_up(self):
        """whether the other end has closed this connection (pages never send more on a poll)"""
        try:
            return bool(select.select([self.connection], [], [], 0)[0]) and \
                not self.connection.recv(1, socket.MSG_PEEK)
        except OSError:
            return True

    def is_hamclock_page(self):
        return urllib.parse.urlsplit(self.path).path.lstrip('/') in HAMCLOCK_PAGE_PATHS

    def hamclock_page(self, method):
        """HamClock's own upload pages, and the commands they use, from this page's own address, so
        the page can show them in its overlay: this page requires every frame in it to send COEP,
        and only from the same address does a frame get it. Same checks as the proxies, except
        X-HamClock-Proxy, which a frame can't send."""
        n = min(int(self.headers.get('Content-Length') or 0), REST_MAX_BODY)
        body = self.rfile.read(n) if method == 'POST' else b''
        if self.headers.get('Host', '') not in OUR_HOSTS:
            return self.text(403, f'Host {self.headers.get("Host")!r} is not this server')
        if self.headers.get('Origin') and self.headers['Origin'] != 'http://' + self.headers['Host']:
            return self.text(403, 'cross-origin request')
        if self.headers.get('Sec-Fetch-Site', 'same-origin') not in ('same-origin', 'none'):
            return self.text(403, 'cross-site request')
        if not args.rest_port:
            return self.text(503, "HamClock's RESTful API is off (see --rest-port)")
        req = f'{method} {self.path} HTTP/1.0\r\nHost: localhost\r\n'
        if self.headers.get('Content-Type'):
            req += f'Content-Type: {self.headers["Content-Type"]}\r\n'
        req += f'Content-Length: {len(body)}\r\n\r\n'
        reply, err = rest_exchange(req.encode('latin-1') + body, f'{method} {self.path} (page)')
        if err:
            return self.text(*err)
        head, _, data = reply.partition(b'\r\n\r\n')
        lines = head.decode('latin-1').split('\r\n')
        try:
            status = int(lines[0].split(' ', 2)[1])
        except (IndexError, ValueError):
            return self.text(502, 'HamClock sent a reply this server could not read')
        self.send_response(status)
        for line in lines[1:]:
            k, _, v = line.partition(':')
            if k.strip().lower() in ('content-type', 'last-modified'):
                self.send_header(k.strip(), v.strip())
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()                      # adds COOP and COEP, as for this page's own files
        self.wfile.write(data)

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
        for line in body.decode('utf-8', 'replace').splitlines():
            if line.startswith('PAGE: '):           # the page's own notes, always
                sys.stderr.write(line + '\n')
            elif args.show_hamclock_log:
                sys.stderr.write(f'HC: {line}\n')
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
        def config():
            c = json.dumps({'log': args.show_hamclock_log, 'build': build_id(),
                            'launcher': args.launcher, 'awake': keep_awake})
            self.wfile.write(f'event: config\ndata: {c}\n\n'.encode())
        try:
            self.wfile.write(b'retry: 2000\n: hello\n\n')      # reconnect every 2 s when lost
            with events_lock:
                told_open = open_seq                    # only pages asked for from now on
                told_awake = awake_seq
            config()
            last = time.time()
            while not stopping.wait(1):
                with events_lock:
                    seq, page, aseq = open_seq, open_page, awake_seq
                if seq != told_open:                    # the launcher asked to show one of HamClock's pages
                    told_open = seq
                    self.wfile.write(f'event: open\ndata: {page}\n\n'.encode())
                if aseq != told_awake:                  # Keep Screen On changed in the launcher
                    told_awake = aseq
                    config()
                # pages never send on this connection, so anything readable is the tab hanging up
                if select.select([self.connection], [], [], 0)[0] and \
                        not self.connection.recv(1, socket.MSG_PEEK):
                    break
                if time.time() - last >= 15:
                    self.wfile.write(b': keepalive\n\n')        # keeps proxies from timing out
                    last = time.time()
            else:
                self.wfile.write(b'event: stopped\ndata: \n\n')
        except OSError:
            pass
        finally:
            with events_lock:
                events_open -= 1
                n = events_open
            if not stopping.is_set():
                sys.stderr.write(f'PAGE disconnected ({n} open)\n')

    def udp(self, method):
        url = urllib.parse.urlsplit(self.path)
        op = url.path[len('/udp/'):]
        q = dict(urllib.parse.parse_qsl(url.query))
        sid = q.get('s', '')
        why = 'UDP is off (--no-udp)' if args.no_udp else self.not_our_page()
        if not why and not re.fullmatch(r'[0-9a-f]{8,64}', sid):
            why = 'bad session'
        if not why and (op, method) not in (('open', 'POST'), ('close', 'POST'), ('next', 'GET')):
            why = f'no {method} /udp/{op}'
        if why:
            sys.stderr.write(f'UDP refused /udp/{op}: {why}\n')
            return self.text(403, why)
        if method == 'POST':
            self.rfile.read(min(int(self.headers.get('Content-Length') or 0), 65536))
        try:
            port, uid = int(q.get('port') or 0), int(q.get('id') or 0)
            wait = min(max(int(q.get('wait') or 20000), 0), 30000) / 1000
        except ValueError:
            return self.text(400, 'bad port, id or wait')

        if op == 'open':
            u, err = udp_open(sid, port, q.get('group', ''))
            return self.text(err[0], err[1]) if err else self.text(200, 'OK', str(u.id).encode())

        with udp_cond:
            u = udp_socks.get(uid)
            if not u or u.sid != sid:
                return self.text(410, 'no such UDP socket')
            if op == 'close':
                u.close('closed')
                return self.text(200, 'OK')
            u.polling += 1
            u.seen = time.time()
            end = time.time() + wait
            while not u.queue and not u.done and not stopping.is_set() and time.time() < end:
                udp_cond.wait(end - time.time())
            u.polling -= 1
            u.seen = time.time()
            got, done = list(u.queue), u.done
            u.queue.clear()
        if got:
            body = b''.join(struct.pack('>I', len(d)) + socket.inet_aton(ip) + d for ip, d in got)
            return self.text(200, 'OK', body)
        return self.text(410, 'closed') if done else self.text(204, '')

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
            dests, why = tcp_destinations(host, port) if n < TCP_MAX_PER_PAGE \
                else (None, f'more than {TCP_MAX_PER_PAGE} connections')
            if not dests:
                log_refusal(f'{host}:{port}', why)
                return self.text(403, why)
            sock, dest, tried = tcp_connect(dests)
            if not sock:
                why = '; '.join(tried)
                sys.stderr.write(f'TCP {host}:{port} failed: {why}\n')
                return self.text(502, tried[-1].split(': ', 1)[-1] if tried else 'no address')
            with tcp_cond:
                c = TCPConn(tcp_next_id, sid, sock, f'{host}:{port}')
                tcp_next_id += 1
                tcp_conns[c.id] = c
            via = f' via {dest[1][0]}:{dest[1][1]}' if f'{host}:{port}' in TCP_UPSTREAM else ''
            if tried:                       # say which address worked after which failed
                via += f' at {dest[1][0]} (after {"; ".join(tried)})'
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


# RESTful API: requests waiting for HamClock, and HamClock's replies
REST_MAX_HEAD = 64 << 10                # request line and headers
REST_MAX_BODY = (64 << 20) + (1 << 20)  # an ADIF log upload can be 64 MB
REST_WAIT = 120                         # seconds to wait for HamClock's reply (big uploads, screenshots)
REST_HOSTS = ('localhost', '127.0.0.1', '[::1]')
rest_cv = threading.Condition()
rest_queue = []                         # request ids for HamClock to collect
rest_pending = {}                       # id: {'req', 'reply', 'done'}
rest_next_id = 0
rest_seen = 0                           # when HamClock last polled /rest/next
rest_waiting = [0]                      # its polls waiting now

def rest_exchange(req, first):
    """hand one request to HamClock and wait for its reply: (reply, None), or (None, (status, why))"""
    global rest_next_id
    with rest_cv:
        # HamClock polls again as soon as it answers, so a running one is nearly always waiting
        if not rest_waiting[0] and time.time() - rest_seen > 3:
            return None, (503, "HamClock isn't running: open it in a browser tab")
        rest_next_id += 1
        rid = rest_next_id
        p = rest_pending[rid] = {'req': req, 'reply': None, 'done': threading.Event()}
        rest_queue.append(rid)
        rest_cv.notify_all()
    t0 = time.time()
    p['done'].wait(REST_WAIT)
    with rest_cv:
        rest_pending.pop(rid, None)
        if rid in rest_queue:
            rest_queue.remove(rid)
    reply = p['reply']
    if reply is None:
        sys.stderr.write(f'REST: {first} -> no reply from HamClock\n')
        return None, (504, 'HamClock did not reply')
    if not reply:
        sys.stderr.write(f'REST: {first} -> empty reply\n')
        return None, (502, 'HamClock closed the connection without replying')
    status = reply[:40].split(b' ', 2)[1:2]
    sys.stderr.write(f'REST: {first} -> {status[0].decode("latin-1") if status else "?"}, '
                     f'{len(reply)} bytes, {time.time() - t0:.2f} s\n')
    return reply, None

class RestHandler(socketserver.StreamRequestHandler):
    """one connection to the RESTful port: pass the request to HamClock and its reply back"""

    def handle(self):
        self.connection.settimeout(30)
        try:
            head = b''
            while b'\r\n\r\n' not in head:
                chunk = self.connection.recv(65536)
                if not chunk:
                    return
                head += chunk
                if len(head) > REST_MAX_HEAD + REST_MAX_BODY:
                    return self.answer(413, 'request too large')
            head, _, body = head.partition(b'\r\n\r\n')
            lines = head.decode('latin-1').split('\r\n')
            hdrs = {}
            for line in lines[1:]:
                k, _, v = line.partition(':')
                hdrs[k.strip().lower()] = v.strip()
            first = lines[0]
            # a web page you visit can't use this port through your browser: browsers send its own
            # name as Host, so insist on this computer's names unless --rest-bind opened it up
            host = re.sub(r':\d+$', '', hdrs.get('host', ''))
            if args.rest_bind in ('127.0.0.1', 'localhost', '::1') and host and host not in REST_HOSTS:
                return self.answer(403, f'Host {host} is not this computer')
            n = int(hdrs.get('content-length') or 0)
            if n > REST_MAX_BODY:
                return self.answer(413, 'request too large')
            while len(body) < n:
                chunk = self.connection.recv(min(1 << 20, n - len(body)))
                if not chunk:
                    return
                body += chunk
        except (OSError, ValueError):
            return
        reply, err = rest_exchange(head + b'\r\n\r\n' + body[:n], first)
        if err:
            return self.answer(*err)
        try:
            self.connection.sendall(reply)
        except OSError:
            pass

    def answer(self, status, msg):
        body = (msg + '\n').encode()
        try:
            self.connection.sendall(f'HTTP/1.0 {status} {msg}\r\nContent-Type: text/plain\r\n'
                                    f'Content-Length: {len(body)}\r\n\r\n'.encode() + body)
        except OSError:
            pass

class RestServer(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True

def start_rest():
    """listen on the RESTful port; on failure say why and carry on without it"""
    if not args.rest_port:
        return
    try:
        family = socket.AF_INET6 if ':' in args.rest_bind else socket.AF_INET
        RestServer.address_family = family
        srv = RestServer((args.rest_bind, args.rest_port), RestHandler)
    except OSError as e:
        print(f'RESTful API off: can not listen on port {args.rest_port}: {e.strerror or e}. '
              f'Is a native HamClock using it? Choose another port (--rest-port).', flush=True)
        args.rest_port = 0
        return
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    print(f"HamClock's RESTful API: http://localhost:{args.rest_port}/   "
          f'(listening on {args.rest_bind}:{args.rest_port})', flush=True)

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
    # it may also ask the HamClock tab to show one of HamClock's pages, with a line "open adif.html",
    # and turn Keep Screen On on or off, with "awake on" or "awake off"
    def watch_stdin():
        for line in sys.stdin.buffer:
            cmd, _, rest = line.decode('utf-8', 'replace').strip().partition(' ')
            if cmd == 'open':
                ask_to_open(rest.strip())
            elif cmd == 'awake':
                set_keep_awake(rest.strip() == 'on')
        server.shutdown()
    threading.Thread(target=watch_stdin, daemon=True).start()
print(f'HamClock: http://localhost:{args.port}/   (listening on {args.bind}:{args.port})', flush=True)
start_rest()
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
