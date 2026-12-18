#!/usr/bin/env python3
"""
wx_throttle_test.py -- prove HamClock keeps good weather when the backend is rate limited.

When its weather source is throttled, wx.pl still answers 200 OK but with temperature_c=-999 and
conditions=Too Many Requests. This runs a real headless HamClock against a mock wx.pl, and jumps
its monotonic clock (LD_PRELOAD, so Linux with cc only) to expire the weather cache right away.

    python3 wx_throttle_test.py ../hamclock-web-800x480 [port [png_dir]]
"""
import calendar
import os
import re
import subprocess
import sys
import tempfile
import time

from hctest import HamClock, Managed, MockBackend

SHIM = r"""
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/syscall.h>
int clock_gettime (clockid_t id, struct timespec *ts) {
    int r = syscall (SYS_clock_gettime, id, ts);
    FILE *fp = id == CLOCK_MONOTONIC ? fopen (getenv ("WX_JUMP"), "r") : NULL;
    long s = 0;
    if (fp) { if (fscanf (fp, "%ld", &s) == 1) ts->tv_sec += s; fclose (fp); }
    return r;
}
"""

WX = """city=Testville
temperature_c=%s
pressure_hPa=%s
pressure_chg=0
humidity_percent=%s
dewpoint=5
wind_speed_mps=3
wind_dir_name=N
clouds=10
conditions=%s
attribution=mock
timezone=%d
"""


class WxBackend(MockBackend):
    mode = "good"
    tz = -18000

    def render(self, path):
        if path.endswith("/wx.pl"):
            if self.mode == "good":
                return (WX % (21.5, 1013, 55, "Clear", self.tz)).encode()
            if self.mode == "throttled":
                return (WX % (-999, -999, -999, "Too Many Requests", self.tz)).encode()
            if self.mode == "error":
                return b"error=Backend trouble\n"
            return None                                 # "down": 404, no data lines
        return super().render(path)

    def n_wx(self):
        return sum(1 for p in self.requests if p.endswith("/wx.pl"))


def main():
    binary = sys.argv[1]
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8093
    png_dir = sys.argv[3] if len(sys.argv) > 3 else None
    work = tempfile.mkdtemp(prefix="wxtest_")
    jump_file = os.path.join(work, "jump")
    with open(os.path.join(work, "shim.c"), "w") as f:
        f.write(SHIM)
    shim = os.path.join(work, "shim.so")
    subprocess.run(["cc", "-shared", "-fPIC", "-o", shim, os.path.join(work, "shim.c")], check=True)

    jumped = 0

    def jump(secs):
        nonlocal jumped
        jumped += secs
        with open(jump_file + ".new", "w") as f:
            f.write(str(jumped))
        os.rename(jump_file + ".new", jump_file)
        time.sleep(4)                                   # let the main loop notice

    jump(0)
    os.environ.update(LD_PRELOAD=shim, WX_JUMP=jump_file)
    mock = WxBackend(calendar.timegm(time.gmtime()))
    hcm = Managed(binary, port=port, backend="127.0.0.1:%d" % mock.port, workdir=work,
                  eeprom_csv=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                          "..", "..", "doc", "eeprom", "hceeprom.csv"))
    hc = HamClock("http://127.0.0.1:%d" % port)
    bad = 0

    def check(what, ok, got):
        nonlocal bad
        bad += not ok
        print("%s  %-58s %s" % ("PASS" if ok else "FAIL", what, got), flush=True)

    def de(who="de"):
        wx = dict(re.findall(r"^%s_(Wx\w+|tz)\s+(.*?)\s*$" % who.upper(),
                             hc.text("/get_%s.txt" % who), re.M))
        return wx.get("WxTemp"), wx.get("WxCondx"), wx.get("WxErr"), wx.get("tz")

    def shot(name):
        if png_dir:
            hc.set_pane(1, "DE_Wx")
            time.sleep(3)
            hc.capture().save_png(os.path.join(png_dir, name + ".png"))

    try:
        hcm.start()
        good = de()
        check("good report is shown", good[1] == "Clear", good)
        good_dx = de("dx")                              # N.B. seeded config has fixed DX time zone
        check("good DX report is shown", good_dx[1] == "Clear", good_dx)
        n = mock.n_wx()
        de(), de("dx"), de(), de("dx")
        check("polling DE and DX uses their own caches", mock.n_wx() == n, mock.n_wx() - n)
        shot("1-good")

        for mode in ("throttled", "error", "down"):
            mock.mode = mode
            n = mock.n_wx()
            jump(56 * 60)
            de()                                        # first call fetches, second is in retry wait
            got = de()
            check("cache expired, backend %s: asked again" % mode, mock.n_wx() > n, mock.n_wx() - n)
            check("cache expired, backend %s: good wx kept" % mode, got == good, got)
            got = de("dx")
            check("cache expired, backend %s: good DX wx kept" % mode, got == good_dx, got)
            shot("2-" + mode)
            mock.mode = "good"
            jump(56 * 60)
            check("backend recovers", de() == good, de())

        # no good report to fall back on: say why, never show -999 or another place's weather
        mock.mode, mock.tz = "throttled", 3600
        n = mock.n_wx()
        hc.text("/set_newde?lat=48&lng=8")
        time.sleep(3)
        got = de()
        check("new DE while throttled: reason, no temperature",
              got[0] is None and got[2] == "Too Many Requests", got)
        check("new DE while throttled: its time zone is still used", got[3] != good[3], got[3])
        shot("3-new-de")
        n = mock.n_wx()
        jump(5 * 60)
        check("does not hammer a throttled backend", mock.n_wx() == n, mock.n_wx() - n)
        mock.mode = "good"
        jump(6 * 60)
        got = de()
        check("new DE recovers about 10 minutes later", got[1] == "Clear", got)
    finally:
        hcm.stop()
        mock.stop()
    print("log: %s" % hcm.logpath)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
