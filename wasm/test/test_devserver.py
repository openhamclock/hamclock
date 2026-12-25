"""devserver.py on its own, without a browser or HamClock: its proxies, relay, UDP and REST port.

Each test starts devserver.py from wasm/ (no build needed) under fakenet.py, which answers name
lookups and connections from a table, so nothing leaves this computer.
"""
import http.client, json, os, socket, struct, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import pytest

from hamclock_targets import REPO, Backend, free_port
from wasm_target import DevServer

pytestmark = pytest.mark.wasm

SCRIPT = os.path.join(REPO, 'wasm', 'devserver.py')
FAKENET = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fakenet.py')
SID = '0123456789abcdef'


@pytest.fixture
def devserver(tmp_path, hc_out, request):
    """devserver(*args, net=None, rest=False): start one; net is fakenet.py's table"""
    started = []

    def start(*args, net=None, rest=False):
        cfg = tmp_path / ('fakenet%d.json' % len(started))
        cfg.write_text(json.dumps(net or {}))
        log = os.path.join(hc_out, 'devserver', '%s-%d.log' % (request.node.name, len(started)))
        ds = DevServer(SCRIPT, log, args, rest=rest, wrapper=[FAKENET, str(cfg)])
        started.append(ds)
        return ds

    yield start
    for ds in started:
        ds.stop()


def call(ds, method, path, body=b'', page=True, headers=None, timeout=30):
    """(status, headers, body) of one request; page=True sends what the browser build's page does"""
    h = {'Host': 'localhost:%d' % ds.port}
    if page:
        h['X-HamClock-Proxy'] = '1'
    h.update(headers or {})
    c = http.client.HTTPConnection('127.0.0.1', ds.port, timeout=timeout)
    try:
        c.request(method, path, body=body if method == 'POST' else None, headers=h)
        r = c.getresponse()
        return r.status, r.headers, r.read()
    finally:
        c.close()


class Echo:
    """a TCP server that sends back what it gets (stands in for rigctld and the like)"""

    def __init__(self):
        self.sock = socket.socket()
        self.sock.bind(('127.0.0.1', 0))
        self.sock.listen(20)
        self.port = self.sock.getsockname()[1]
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            try:
                c, _ = self.sock.accept()
            except OSError:
                return
            threading.Thread(target=self.echo, args=(c,), daemon=True).start()

    @staticmethod
    def echo(c):
        with c:
            while True:
                d = c.recv(4096)
                if not d:
                    return
                c.sendall(d)

    def close(self):
        self.sock.close()


@pytest.fixture
def echo():
    e = Echo()
    yield e
    e.close()


# ------------------------------------------------------------------------------------------------
# the TCP relay (DX cluster, rigctld, rotctld, flrig, gpsd)
# ------------------------------------------------------------------------------------------------

def relay_net(echo_port):
    to = '127.0.0.1:%d' % echo_port
    return {'hosts': {'localhost': {'inet': [['127.0.0.1', None]], 'any': [['127.0.0.1', None]]},
                      'lan.test': {'inet': [['192.168.77.5', None]], 'any': [['192.168.77.5', None]]}},
            'connect': {'127.0.0.1:4532': to, '127.0.0.1:2947': to, '192.168.77.5:12345': to,
                        '127.0.0.1:7300': to, '127.0.0.1:7301': to}}


def tcp_open(ds, host, port):
    return call(ds, 'POST', '/tcp/open?s=%s&host=%s&port=%d' % (SID, host, port))


LAUNCHER_CASES = [
    # host, port, status, words in the reply
    ('localhost', 4532, 200, []),                                 # rigctld on this computer
    ('127.0.0.1', 2947, 200, []),                                 # gpsd
    ('lan.test', 12345, 200, []),                                 # flrig elsewhere on the network
    ('localhost', 7300, 200, []),                                 # allowed by name
    ('localhost', 7301, 200, []),                                 # allowed by address, asked by name
    ('localhost', 2222, 403, ['Local Devices', '4532']),          # another local port: says how
    ('lan.test', 7300, 403, ['Local Devices']),                   # the allowed entry is localhost's
    ('169.254.169.254', 4532, 403, ['not a public address']),     # link-local (cloud metadata)
    ('0.0.0.0', 4532, 403, []),
    ('1.1.1.1', 80, 403, ['port 80 is not allowed']),
    ('100.64.1.1', 4532, 502, []),                                # CGNAT/Tailscale: allowed, nothing there
    ('8.8.8.8', 7300, 502, []),                                   # a public DX cluster port
    ('8.8.8.8', 23, 502, []),                                     # telnet
    ('8.8.8.8', 4532, 502, []),                                   # a public rig port is just a public port
]


def test_relay_rules_launcher(devserver, echo):
    ds = devserver('--launcher', '--tcp-allow', 'localhost:7300', '--tcp-allow', '127.0.0.1:7301',
                   net=relay_net(echo.port))
    bad = []
    for host, port, want, words in LAUNCHER_CASES:
        status, _, body = tcp_open(ds, host, port)
        text = body.decode(errors='replace')
        if status != want or not all(w in text for w in words):
            bad.append('%s:%d -> %d %s (wanted %d %s)' % (host, port, status, text.strip()[:120], want, words))
        if status == 200:
            call(ds, 'POST', '/tcp/close?s=%s&id=%s' % (SID, text))
    assert not bad, '\n'.join(bad)


def test_relay_rules_plain(devserver, echo):
    ds = devserver(net=relay_net(echo.port))
    status, _, body = tcp_open(ds, 'localhost', 2222)
    assert status == 403 and b'--tcp-allow localhost:2222' in body       # names the option
    assert tcp_open(ds, 'localhost', 4532)[0] == 200


def test_relay_round_trip(devserver, echo):
    ds = devserver(net=relay_net(echo.port))
    status, _, body = tcp_open(ds, 'localhost', 4532)
    assert status == 200
    cid = body.decode()
    assert call(ds, 'POST', '/tcp/send?s=%s&id=%s' % (SID, cid), b'f\n')[0] == 200
    got, t0 = b'', time.time()
    while b'f\n' not in got and time.time() - t0 < 10:
        status, _, body = call(ds, 'GET', '/tcp/poll?s=%s&ids=%s&wait=2000' % (SID, cid))
        assert status == 200
        got += body
    assert got.startswith(('%s 2 0\n' % cid).encode()) and got.endswith(b'f\n')
    assert call(ds, 'POST', '/tcp/close?s=%s&id=%s' % (SID, cid))[0] == 200


def localhost_twice(echo_port, first, silent=False):
    """localhost resolving to `first` (a stand-in for ::1) before 127.0.0.1, as on Windows, with
    the device on 127.0.0.1 only"""
    net = relay_net(echo_port)
    net['hosts']['localhost'] = {'inet': [['127.0.0.1', None]],
                                 'any': [['127.0.0.1', first], ['127.0.0.1', None]]}
    if silent:
        net['silent'] = ['127.0.0.1:%d' % first]
    return net


def test_relay_tries_the_next_address(devserver, echo):
    """the first address refuses (nothing on ::1): the relay goes on to 127.0.0.1"""
    ds = devserver(net=localhost_twice(echo.port, free_port()))
    status, _, body = tcp_open(ds, 'localhost', 4532)
    assert status == 200, body
    call(ds, 'POST', '/tcp/close?s=%s&id=%s' % (SID, body.decode()))
    assert 'open at 127.0.0.1 (after 127.0.0.1: ' in ds.output()        # the log says what happened


def test_relay_shares_its_time_limit(devserver, echo):
    """the first address never answers: the relay gives it half its 10 s, then tries the next"""
    ds = devserver(net=localhost_twice(echo.port, free_port(), silent=True))
    t0 = time.time()
    status, _, body = tcp_open(ds, 'localhost', 4532)
    took = time.time() - t0
    assert status == 200, body
    assert 4 < took < 8, took
    call(ds, 'POST', '/tcp/close?s=%s&id=%s' % (SID, body.decode()))


def test_relay_reports_the_failure(devserver, echo):
    """no address answers: 502 with the last error, and a log line naming each"""
    net = relay_net(echo.port)
    a, b = free_port(), free_port()
    net['hosts']['dev.test'] = {'inet': [['127.0.0.1', a]], 'any': [['127.0.0.1', a], ['127.0.0.1', b]]}
    ds = devserver(net=net)
    status, _, body = tcp_open(ds, 'dev.test', 4532)
    assert status == 502 and b'refused' in body.lower(), body
    assert ds.output().lower().count('refused') >= 2                     # both addresses tried


def test_relay_only_for_the_page(devserver, echo):
    ds = devserver(net=relay_net(echo.port))
    path = '/tcp/open?s=%s&host=localhost&port=4532' % SID
    assert call(ds, 'POST', path, page=False)[0] == 403                                 # no X-HamClock-Proxy
    assert call(ds, 'POST', path, headers={'Host': 'evil.example'})[0] == 403           # another site's name
    assert call(ds, 'POST', path, headers={'Origin': 'http://evil.example'})[0] == 403  # cross-origin
    assert call(ds, 'POST', '/tcp/open?s=xyz&host=localhost&port=4532')[0] == 403        # bad session


# ------------------------------------------------------------------------------------------------
# the backend proxy (/ohb)
# ------------------------------------------------------------------------------------------------

@pytest.fixture
def backend():
    b = Backend(headers={'Remote_Addr': '203.0.113.7'})
    yield b
    b.stop()


def test_backend_proxy(devserver, backend):
    ds = devserver('--backend-url', backend.url, '--no-xhttp')
    status, h, body = call(ds, 'GET', '/ohb/ham/HamClock/cty/cty_wt_mod-ll-dxcc.txt')
    assert status == 200 and len(body) >= 800000 and b'VE 56.1' in body
    assert h['Content-Type'] == 'text/plain'
    # the address the backend saw, HamClock's Public IP
    assert h['Remote_Addr'] == '203.0.113.7'
    assert call(ds, 'GET', '/ohb/ham/HamClock/nothing-here.txt')[0] == 404            # passed through
    assert call(ds, 'GET', '/ohb/ham/HamClock/ONTA/onta.txt', page=False)[0] == 403
    assert backend.requests.count('/ham/HamClock/ONTA/onta.txt') == 0                 # never asked


class Says(ThreadingHTTPServer):
    """answers every request with Remote_Addr: who, to tell which server a request reached"""

    def __init__(self, who):
        class H(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                self.send_response(200)
                self.send_header('Remote_Addr', who)
                self.send_header('Content-Length', '0')
                self.end_headers()

        super().__init__(('127.0.0.1', 0), H)
        self.port = self.server_address[1]
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def stop(self):
        self.shutdown()
        self.server_close()


def test_backend_over_ipv4_first(devserver):
    """dual.test has an IPv4 address and an IPv6 one, which the system would try first; stand-ins
    on two ports say which was used. Native HamClock uses IPv4 only, and its Public IP field holds
    16 characters, too few for an IPv6 address."""
    v4, v6 = Says('v4'), Says('v6')
    try:
        net = {'hosts': {'dual.test': {'inet': [['127.0.0.1', v4.port]],
                                       'any': [['127.0.0.1', v6.port], ['127.0.0.1', v4.port]]}}}
        ds = devserver('--backend-url', 'http://dual.test:1', '--no-xhttp', net=net)
        assert call(ds, 'GET', '/ohb/x')[1]['Remote_Addr'] == 'v4'
        v4.stop()                                                   # IPv4 refused: IPv6 then
        assert call(ds, 'GET', '/ohb/x')[1]['Remote_Addr'] == 'v6'
        net['hosts']['dual.test']['inet'] = []                      # no IPv4 address at all
        ds2 = devserver('--backend-url', 'http://dual.test:1', '--no-xhttp', net=net)
        assert call(ds2, 'GET', '/ohb/x')[1]['Remote_Addr'] == 'v6'
    finally:
        v6.stop()


# ------------------------------------------------------------------------------------------------
# UDP (the DX Cluster pane's spots from WSJT-X, JTDX and loggers)
# ------------------------------------------------------------------------------------------------

def udp_next(ds, uid, wait=3000):
    """[(from_ip, data)] from one /udp/next, or the status if not 200"""
    status, _, body = call(ds, 'GET', '/udp/next?s=%s&id=%s&wait=%d' % (SID, uid, wait))
    if status != 200:
        return status
    out = []
    while body:
        n = struct.unpack('>I', body[:4])[0]
        out.append((socket.inet_ntoa(body[4:8]), body[8:8 + n]))
        body = body[8 + n:]
    return out


def test_udp_packets(devserver):
    ds = devserver()
    port = free_port()
    status, _, body = call(ds, 'POST', '/udp/open?s=%s&port=%d' % (SID, port))
    assert status == 200
    uid = body.decode()
    assert udp_next(ds, uid, wait=200) == 204                       # nothing yet
    tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    tx.sendto(b'spot one', ('127.0.0.1', port))
    tx.sendto(b'spot two', ('127.0.0.1', port))
    got, t0 = [], time.time()
    while len(got) < 2 and time.time() - t0 < 5:
        r = udp_next(ds, uid)
        assert isinstance(r, list), r
        got += r
    assert got == [('127.0.0.1', b'spot one'), ('127.0.0.1', b'spot two')]
    assert call(ds, 'POST', '/udp/close?s=%s&id=%s' % (SID, uid))[0] == 200
    assert udp_next(ds, uid) == 410
    tx.close()


def test_udp_refusals(devserver):
    ds = devserver()
    status, _, body = call(ds, 'POST', '/udp/open?s=%s&port=80' % SID)
    assert status == 403 and b'1024 to 65535' in body
    status, _, body = call(ds, 'POST', '/udp/open?s=%s&port=%d&group=10.1.2.3' % (SID, free_port()))
    assert status == 400 and b'not a multicast group' in body
    assert call(ds, 'POST', '/udp/open?s=%s&port=%d' % (SID, free_port()), page=False)[0] == 403


def test_udp_port_taken(devserver):
    """another program has the port without sharing it: say what to do"""
    ds = devserver()
    other = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    other.bind(('127.0.0.1', 0))
    try:
        status, _, body = call(ds, 'POST', '/udp/open?s=%s&port=%d' % (SID, other.getsockname()[1]))
        assert status == 409 and b'in use by another program' in body and b'multicast' in body
    finally:
        other.close()


def test_udp_off(devserver):
    ds = devserver('--no-udp')
    status, _, body = call(ds, 'POST', '/udp/open?s=%s&port=%d' % (SID, free_port()))
    assert status == 403 and b'--no-udp' in body


# ------------------------------------------------------------------------------------------------
# the RESTful port: requests go to the page (HamClock) and its replies come back
# ------------------------------------------------------------------------------------------------

def rest_request(port, raw, timeout=30):
    s = socket.create_connection(('127.0.0.1', port), timeout)
    try:
        s.sendall(raw)
        out = b''
        while True:
            d = s.recv(65536)
            if not d:
                return out
            out += d
    finally:
        s.close()


def test_rest_needs_the_page(devserver):
    ds = devserver(rest=True)
    reply = rest_request(ds.rest_port, b'GET /get_sys.txt HTTP/1.0\r\nHost: localhost\r\n\r\n')
    assert reply.startswith(b'HTTP/1.0 503') and b'open it in a browser tab' in reply


def test_rest_round_trip(devserver):
    ds = devserver(rest=True)
    assert json.loads(call(ds, 'GET', '/rest/info')[2]) == {'port': ds.rest_port}
    seen = []

    def page():                                     # what the browser build's page does
        status, h, req = call(ds, 'GET', '/rest/next?wait=10000')
        seen.append(req)
        if status == 200:
            body = b'UpTime 0d00:01:02\n'
            call(ds, 'POST', '/rest/reply?id=' + h['X-Rest-Id'],
                 b'HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\n\r\n' % len(body) + body)

    t = threading.Thread(target=page)
    t.start()
    time.sleep(0.5)                                  # the page is now waiting
    reply = rest_request(ds.rest_port, b'GET /get_sys.txt HTTP/1.0\r\nHost: localhost\r\n\r\n')
    t.join(15)
    assert seen and seen[0].startswith(b'GET /get_sys.txt HTTP/1.0\r\n')
    assert reply.startswith(b'HTTP/1.0 200 OK') and reply.endswith(b'UpTime 0d00:01:02\n')


def test_rest_only_this_computer(devserver):
    """a web page can't reach the RESTful port through a browser: it would send its own name"""
    ds = devserver(rest=True)
    reply = rest_request(ds.rest_port, b'GET /get_sys.txt HTTP/1.0\r\nHost: evil.example\r\n\r\n')
    assert reply.startswith(b'HTTP/1.0 403')
    assert call(ds, 'GET', '/rest/next?wait=0', page=False)[0] == 403
