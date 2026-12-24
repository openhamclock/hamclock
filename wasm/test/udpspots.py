#!/usr/bin/env python3
"""
Send HamClock's DX Cluster pane UDP spots, as WSJT-X, JTDX and some loggers do, to try its UDP
listening without them. Works with the browser build (through devserver.py) and with a native
HamClock alike. Python 3 standard library only.

SET UP HAMCLOCK FIRST

  In HamClock's Setup, page 1:  Cluster? Yes   UDP? Yes   port 2237
    host WSJT-X                 for a plain port (WSJT-X's own default)
    host 224.0.0.1              for a multicast group (any 224.0.0.0 to 239.255.255.255), which
                                other programs can share
  Show the DX Cluster pane. With "UDP sets DX?" Yes (Setup page 5), each spot also moves DX.
  HamClock shows only spots that name your own callsign as the receiving station, unless Setup's
  "Show UDP spots?" (page 5) is All: give your callsign with --de.

RUN

    python3 udpspots.py --de KF0VWD EN11            a WSJT-X status packet to 127.0.0.1:2237
    python3 udpspots.py --de KF0VWD EN11 --group 224.0.0.1
                                                    the same to the multicast group
    python3 udpspots.py --de KF0VWD EN11 --format all --count 3 --every 5
                                                    WSJT-X, then an XML spot (N1MM, DXLog), then an
                                                    ADIF record (Log4OM), three of each, 5 s apart
    python3 udpspots.py --de KF0VWD EN11 --to 192.168.1.20:2237
                                                    to HamClock on another computer: for the
                                                    browser build there, tick "Accept UDP from
                                                    other computers" in its launcher's Local Devices

  Each spot is a different station from a short list (a JA in Tokyo, a VK in Sydney ...), on 20 m,
  and shows in the DX Cluster pane. XML spots need HamClock's country data from its backend to
  place the stations; the WSJT-X and ADIF ones carry their own grids.
"""
import argparse, socket, struct, sys, time
from datetime import datetime, timezone

STATIONS = [            # dx call, grid, DXCC entity number
    ('JA1ABC', 'PM95', 339), ('VK2XYZ', 'QF56', 150), ('G4DEF', 'IO91', 223), ('ZS6GHI', 'KG44', 462),
    ('PY2JKL', 'GG66', 108), ('VE3MNO', 'FN03', 1), ('DL1PQR', 'JO62', 230), ('LU1STU', 'GF05', 100),
]


def qstr(s):
    """a QDataStream utf8 string, as WSJT-X sends them"""
    b = s.encode()
    return struct.pack('>I', len(b)) + b


def wsjtx_status(dx_call, dx_grid, de_call, de_grid, hz, mode='FT8'):
    """a WSJT-X Status message (type 1): what HamClock reads as the station being worked"""
    return (struct.pack('>III', 0xADBCCBDA, 2, 1) + qstr('WSJT-X')
            + struct.pack('>Q', hz) + qstr(mode) + qstr(dx_call) + qstr('-10') + qstr(mode)
            + struct.pack('>???II', False, False, False, 1200, 1500)       # tx enabled, transmitting, decoding, rx df, tx df
            + qstr(de_call) + qstr(de_grid) + qstr(dx_grid)
            + struct.pack('>?', False) + qstr('') + struct.pack('>?BII', False, 0, 20, 15)
            + qstr('Default') + qstr(''))


def xml_spot(dx_call, de_call, khz, mode='CW'):
    """an XML spot, as N1MM Logger+ and DXLog broadcast them"""
    ts = datetime.now(timezone.utc).strftime('%Y-%m-%d %H:%M:%S')    # the form HamClock reads
    return (f'<?xml version="1.0" encoding="utf-8"?>\n<spot>\n  <action>add</action>\n'
            f'  <dxcall>{dx_call}</dxcall>\n  <frequency>{khz:.1f}</frequency>\n'
            f'  <spottercall>{de_call}</spottercall>\n  <comment>udpspots.py</comment>\n'
            f'  <spotterstation>{de_call}</spotterstation>\n  <timestamp>{ts}</timestamp>\n'
            f'  <mode>{mode}</mode>\n</spot>').encode()


def adif_record(dx_call, dx_grid, dx_dxcc, de_call, de_grid, khz, mode='SSB'):
    """an ADIF QSO record, as Log4OM and other loggers send them"""
    now = datetime.now(timezone.utc)
    fields = [('CALL', dx_call), ('FREQ', f'{khz / 1000:.4f}'), ('MODE', mode),
              ('QSO_DATE', now.strftime('%Y%m%d')), ('TIME_ON', now.strftime('%H%M')),
              ('GRIDSQUARE', dx_grid), ('DXCC', str(dx_dxcc)), ('STATION_CALLSIGN', de_call),
              ('MY_GRIDSQUARE', de_grid), ('MY_DXCC', '291')]
    return (''.join(f'<{k}:{len(v)}>{v} ' for k, v in fields) + '<EOR>\n').encode()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--de', nargs=2, metavar=('CALL', 'GRID'), required=True,
                    help='your callsign and grid: HamClock takes only spots received by its own call')
    ap.add_argument('--to', default='127.0.0.1:2237', metavar='HOST:PORT', help='where to send (default %(default)s)')
    ap.add_argument('--group', metavar='ADDR', help='send to this multicast group instead, at --port')
    ap.add_argument('--port', type=int, default=2237, help='port for --group (default %(default)s)')
    ap.add_argument('--format', choices=['wsjtx', 'xml', 'adif', 'all'], default='wsjtx')
    ap.add_argument('--count', type=int, default=1, help='how many of each (default 1)')
    ap.add_argument('--every', type=float, default=3, help='seconds between packets (default 3)')
    args = ap.parse_args()
    de_call, de_grid = args.de[0].upper(), args.de[1]

    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if args.group:
        dest = (args.group, args.port)
        s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)       # this network only
        s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_LOOP, 1)      # and this computer
    else:
        host, _, port = args.to.rpartition(':')
        dest = (host, int(port))
    formats = ['wsjtx', 'xml', 'adif'] if args.format == 'all' else [args.format]
    n = 0
    for i in range(args.count):
        for fmt in formats:
            call, grid, dxcc = STATIONS[n % len(STATIONS)]
            khz = 14074.0 + n * 0.5 if fmt == 'wsjtx' else 14025.0 + n if fmt == 'xml' else 14250.0 + n
            if fmt == 'wsjtx':
                pkt = wsjtx_status(call, grid, de_call, de_grid, int(khz * 1000))
            elif fmt == 'xml':
                pkt = xml_spot(call, de_call, khz)
            else:
                pkt = adif_record(call, grid, dxcc, de_call, de_grid, khz)
            s.sendto(pkt, dest)
            print(f'sent {fmt:5} {call:7} {khz:8.1f} kHz to {dest[0]}:{dest[1]} ({len(pkt)} bytes)', flush=True)
            n += 1
            if n < args.count * len(formats):
                time.sleep(args.every)


if __name__ == '__main__':
    main()
