"""Run a Python script (devserver.py) with a fake network, so tests never leave this computer.

usage: python3 fakenet.py CONFIG.json SCRIPT [ARGS...]

CONFIG.json:
  "hosts":   {"name": {"inet": [[ip, port], ...], "any": [[ip, port], ...]}}
             what socket.getaddrinfo returns for a name: "inet" when asked for IPv4 only, "any"
             otherwise (system order; put a stand-in for an IPv6 address first). A port of null
             means the port asked for. Every address is IPv4 here, even a stand-in for IPv6, so
             tests work where there's no IPv6, but its port can differ, to tell them apart.
  "connect": {"ip:port": "ip:port"}
             connections to the first go to the second (a test server on a free port).
Connections to any other address that isn't on this computer are refused at once.
"""
import ipaddress, json, runpy, socket, sys

with open(sys.argv[1]) as f:
    CFG = json.load(f)
HOSTS = CFG.get('hosts', {})
CONNECT = {tuple(k.rsplit(':', 1)): v for k, v in CFG.get('connect', {}).items()}

_getaddrinfo = socket.getaddrinfo


def getaddrinfo(host, port, family=0, type=0, proto=0, flags=0):
    h = HOSTS.get(host)
    if h is None:
        return _getaddrinfo(host, port, family, type, proto, flags)
    addrs = h.get('inet', []) if family == socket.AF_INET else h.get('any', [])
    if family == socket.AF_INET6 or not addrs:
        raise socket.gaierror(socket.EAI_NONAME, 'no such address (fakenet)')
    return [(socket.AF_INET, type or socket.SOCK_STREAM, 6, '', (ip, int(p if p is not None else port)))
            for ip, p in addrs]


socket.getaddrinfo = getaddrinfo


def _target(address):
    if not isinstance(address, tuple) or len(address) < 2:
        return address
    to = CONNECT.get((str(address[0]), str(address[1])))
    if to:
        ip, port = to.rsplit(':', 1)
        return (ip, int(port))
    try:
        ip = ipaddress.ip_address(str(address[0]).split('%')[0])
    except ValueError:
        return address
    if not ip.is_loopback:
        raise ConnectionRefusedError(111, 'Connection refused (fakenet)')
    return address


_connect, _connect_ex = socket.socket.connect, socket.socket.connect_ex
socket.socket.connect = lambda self, address: _connect(self, _target(address))
socket.socket.connect_ex = lambda self, address: _connect_ex(self, _target(address))

sys.argv = sys.argv[2:]
runpy.run_path(sys.argv[0], run_name='__main__')
