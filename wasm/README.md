# HamClock in a web browser (WebAssembly)

The HamClock client (`../ESPHamClock`, its `_WEB_ONLY` build) compiled with
[Emscripten](https://emscripten.org) to WebAssembly and drawn into a canvas on a web page. A small
local Python server gives the page the headers browsers need for HamClock's threads, and passes
its connections on to the backend and to the services browsers can't reach directly.

## Why a browser version

It's the same HamClock, built from the same code as the other versions, so it picks up fixes and
new features with each build. What changes is where it runs: one build works on macOS, Windows and
Linux in a browser people already have, with nothing to install beyond Python 3, and no X11,
framebuffer or per-system packaging to look after. It runs inside the browser's sandbox, keeps its
settings in the browser, and scales to fit the window. Trying HamClock, running it on a computer
that isn't set up for development, or keeping it in a tab next to other work all become simpler.

## Files

- `wasm_glue.cpp`: the C++ entry points the page calls: the framebuffer, a lock-free input queue
  drained by an input thread, links going out, and restarts (through `hamclock_restart_hook`, as
  Vega does).
- `WiFiClient_wasm.cpp`, `WiFiServer_wasm.cpp`, `WiFiUdp_wasm.cpp`: HamClock's network
  connections in the browser: HTTP through the browser's fetch, other TCP through `devserver.py`'s
  relay, and the RESTful API's requests and the DX Cluster's UDP spots, which `devserver.py` takes
  on HamClock's behalf (`WiFiServer_wasm.cpp` and `WiFiUdp_wasm.cpp` are built in place of
  `ArduinoLib/WiFiServer.cpp` and `ArduinoLib/WiFiUdp.cpp`).
- `CMakeLists.txt`: out-of-tree Emscripten CMake build; reads source lists from `ESPHamClock/`
  Makefiles so they stay in sync.
- `index.html`: the page: canvas, mouse, touch and keyboard, links, saved settings, and notices
  when its server stops or HamClock is open in another tab. Its tab icon is `windows/hamclock.ico` and
  `ESPHamClock/hamclock.png` (the same picture as the other versions'), copied into each build;
  The PNG is for Safari.
- `devserver.py`: the local server, Python standard library only. It serves the page with the
  COOP/COEP headers `SharedArrayBuffer` needs, proxies the backend, fetches third-party HTTPS APIs
  (hams.at, Meshtastic), and relays the TCP connections browsers can't make (HamAlert, DX
  clusters, APRS-IS). It also takes HamClock's RESTful API port (8080) for HamClock. It listens on
  127.0.0.1 only, unless told otherwise.
- `launcher.py`: an optional window (Python with tkinter) to choose a size and a backend, start
  and stop HamClock, and see its output. Its HamClock menu opens HamClock's upload pages, the
  RESTful API's and local devices' settings, and Keep Screen On.
- `windows/`: the Microsoft Store package: its manifest, icons, build script and test.
- `test/standins.py`: stand-ins for rigctld, rotctld, flrig and gpsd, to try HamClock's rig,
  rotator and GPS links without the hardware (any HamClock, not only this build), and
  `test/standins_check.py`, which checks each link against them through the RESTful API; and
  `test/udpspots.py`, which sends the DX Cluster pane UDP spots as WSJT-X and loggers do.
- `test/test_*.py`, `test/conftest.py` and the modules they use: the tests (pytest), which CI runs
  too; see [Tests](#tests).
- `build/`: build output, ignored by git.

## Download and Run

A short user guide for the launcher, with screenshots, is in
[docs/user-guide.qmd](docs/user-guide.qmd). Releases include it as a PDF, in the zip next to the
launcher (Help > User Guide opens it) and as a download of its own. `quarto render
wasm/docs/user-guide.qmd` makes the PDF (the screenshots are in Git LFS, so a clone needs
[Git LFS](https://git-lfs.com) installed to have them); `wasm/build_all.sh` then copies it into
`wasm/dist`. The
*Wasm user guide* workflow renders it on each change to `wasm/docs`, with the PDF as an artifact.

### Prerequisites

- Python 3, and a recent Chrome, Edge, Firefox or Safari (15.2 or later). The launcher also needs
  tkinter, which the [python.org](https://www.python.org/downloads/) installers for macOS and Windows
  include. Homebrew's Python needs `brew install python-tk`, and Linux distributions package it
  separately (`python3-tk`).

### Download

Download `hamclock-wasm-<tag>.zip` from the
[Latest Release](https://github.com/openhamclock/hamclock/releases/latest) page (or check
[all releases](https://github.com/openhamclock/hamclock/releases) for beta builds) and unzip it.

### Run

With the launcher, from inside the unzipped folder:

```sh
python3 launcher.py                        # macOS and Linux
py launcher.py                             # Windows (python3 there usually opens the Microsoft Store)
```

Choose a size and a backend (Open HamClock Backend, hamclock.com, or your own host:port), then
**Start HamClock**: HamClock opens in your default browser, and the window shows HamClock's output.
**Stop HamClock** stops the server; the browser tab says so, and carries on if you start it again.
Sizes that haven't been built are greyed out.

Or run one size's server directly without tkinter and open http://localhost:8000/:

```sh
python3 1600x960/devserver.py
python3 1600x960/devserver.py --backend-url http://myserver.example.com:80
```

`python3 devserver.py --help` lists its options, such as `--port`, `--tcp-allow` to let the relay
reach another `host:port` on your own computer or network, `--no-tcp` to turn the relay off,
`--rest-port` and `--rest-bind` for the RESTful API, `--udp-lan` and `--no-udp` for UDP spots, and
`--keep-screen-on`.

HamClock's RESTful API, the commands and pages other programs and scripts use (such as
`get_de.txt`, `set_newdx`, `get_capture.bmp`, and the ADIF, parks and antennas upload pages), is at
http://localhost:8080/ while the HamClock tab is open, as it is on the other ports; the launcher
shows the address in its status line. The launcher's **HamClock** menu shows the **ADIF Log**,
**Hunted Parks** and **Antennas** pages over the clock in the HamClock tab, opening the tab first if
it isn't open. It's for this computer only unless **Allow other computers on my network**, in the
menu's **REST Server Settings** (or `--rest-bind 0.0.0.0`), opens it up; HamClock's API has no
password. With no HamClock tab open it answers that HamClock isn't running. If another program,
such as a native HamClock, already uses 8080, choose another port in REST Server Settings or with
`--rest-port`.

Rig control (rigctld or flrig), a rotator (rotctld) and a GPS (gpsd) are set up in HamClock's Setup,
as on the other ports: clicking a spot tunes the radio, the Rotator pane turns the antenna, and gpsd
sets DE's location. `devserver.py` reaches them on this computer or your network on their usual
ports (4532, 4533, 12345 and 2947). For one on another port, or anything else on your network such
as a DX cluster node, add its `host:port`, as entered in Setup, in the launcher's **HamClock** menu,
**Local Devices** (or with `--tcp-allow`); the launcher's output says so when the relay refuses one.
To try them without a radio, rotator or GPS, `python3 wasm/test/standins.py` stands in for all four
and shows what HamClock sends them; `--help` has examples, such as keying the radio.
`python3 wasm/test/standins_check.py` checks each link against them, PASS or FAIL, through the
RESTful API, and puts your panes back afterwards; the top of the file says what to set in Setup.

The DX Cluster pane can also take spots that WSJT-X, JTDX and some loggers (N1MM, DXLog, Log4OM)
send as UDP packets, as on the other ports: in Setup, Cluster? Yes and UDP? Yes, with WSJT-X's port
(2237 by default) and either a host name such as WSJT-X for that port, or a multicast group such as
224.0.0.1, which several programs can share; WSJT-X's side is Settings, Reporting, UDP Server
(127.0.0.1 or the group, and the port). `devserver.py` listens for HamClock. On a port it
takes packets from this computer only, unless **Accept UDP spots from other computers** in the
launcher's **Local Devices** (or `--udp-lan`); a multicast group is joined for your whole network.
If another program (GridTracker, JTAlert, a native HamClock) already has the port, the launcher's
output says so: have both use a multicast group instead. `python3 wasm/test/udpspots.py --de
YOURCALL GRID` sends test spots without WSJT-X; `--help` has more.

Settings are kept in the browser (IndexedDB), per browser and per address, so they survive
reloads and restarts. HamClock runs in one tab at a time: a second tab waits until the first is
closed.

Browsers pause tabs that are hidden, and everything stops while the computer sleeps; HamClock
included. It catches up by itself when it's back: the clock is right at once, the panes refresh,
and rig, rotator and cluster connections reconnect (you may see "PTT query failed" briefly). The
launcher's output says how long it was paused. While paused, HamClock doesn't follow a satellite
with the rotator, sound alarms, or answer the RESTful API. For a HamClock display, give it its own
window rather than a background tab. The launcher's **Keep Screen On**, in its **HamClock** menu and
on unless you uncheck it, stops the screen saver and display sleep while the HamClock tab shows,
which is often what lets the browser pause it (Chrome, Edge, Safari 16.4 and later, Firefox 126 and
later). It can be changed while HamClock runs; without the launcher, use `--keep-screen-on` or open
the page with `?awake=1`.

## Build from Source

### Build Prerequisites

- [Emscripten](https://emscripten.org/docs/getting_started/downloads.html) 6.0.3 (the tested
  version), plus `cmake` and Python 3:

  ```sh
  git clone https://github.com/emscripten-core/emsdk.git ~/emsdk
  ~/emsdk/emsdk install 6.0.3 && ~/emsdk/emsdk activate 6.0.3
  ```

### Build

From the repository root, in a shell where Emscripten is set up:

```sh
source ~/emsdk/emsdk_env.sh
emcmake cmake -S wasm -B wasm/build/800x480 -DHC_SIZE=800x480
cmake --build wasm/build/800x480 -j
```

- Valid `HC_SIZE` values are `800x480` (default), `1600x960`, `2400x1440`, and `3200x1920`.
- Each size builds out-of-tree into `wasm/build/<size>/` and stages `hamclock.js`,
  `hamclock.wasm`, `index.html`, and `devserver.py` there. Because each size has its own build
  directory, building multiple sizes does not clobber object files or interfere with native builds
  in `ESPHamClock/`.
- To build all four sizes at once and assemble `wasm/dist/`, a clean folder with only what runs
  (`launcher.py`, and for each size `hamclock.js`, a stripped `hamclock.wasm`, `index.html` and
  `devserver.py`, the same layout as the release zip):
  ```sh
  wasm/build_all.sh                    # or name sizes: wasm/build_all.sh 800x480 1600x960
  python3 wasm/dist/launcher.py
  ```
  `wasm/dist/` can be zipped or copied to another computer as it is; the `wasm/build/` folders
  also hold CMake's files and object files. The script checks for Emscripten first, and CMake only
  recompiles what changed. `--no-strip` keeps the debug info.
- To strip one size by hand (about 2.0 MB down to 1.8 MB at 800x480), run Binaryen's `wasm-opt`
  from `emsdk`:
  ```sh
  "$(em-config BINARYEN_ROOT)/bin/wasm-opt" \
    --enable-threads --enable-bulk-memory --enable-mutable-globals --enable-sign-ext \
    --strip-debug -O2 wasm/build/800x480/hamclock.wasm -o wasm/build/800x480/hamclock.wasm
  ```

### Microsoft Store Package

`wasm\windows\build_msix.ps1` packs `wasm/dist/` with the launcher, Python and tkinter into
`wasm\build\HamClock-<version>.msix`, so users don't need Python. It runs on Windows and needs Python 3
with tkinter, `pip install pyinstaller==6.22.3` and the Windows SDK:

```powershell
wasm\windows\build_msix.ps1 -Version 4.35.0
```

The package isn't signed: the Microsoft Store signs it when it's published, so Windows won't install it
directly. To try the app without installing it, run `wasm\build\msix\HamClock\HamClock.exe`.
`RELEASE.md` covers the package for the Store.

### Run from Source Build

```sh
python3 wasm/launcher.py                   # macOS and Linux: uses wasm/build/
py wasm\launcher.py                        # Windows
python3 wasm/dist/launcher.py              # after build_all.sh: uses wasm/dist/
```

Or run one size directly:

```sh
python3 wasm/build/800x480/devserver.py
```

### Tests

`wasm/test` holds tests for pytest: CI runs them after each build (advisory for now: a failure shows
in the workflow, with logs and screenshots in its `test-results` artifact, but doesn't fail it), and
they run the same way on your computer. Once:

```sh
python3 -m pip install -r wasm/test/requirements.txt
python3 -m playwright install chromium
```

Then, from the repo:

```sh
python3 -m pytest wasm/test                       # everything (about a minute, with a build)
python3 -m pytest wasm/test -m "not hamclock"     # devserver.py only: a few seconds, no build needed
python3 -m pytest wasm/test -k menu               # tests whose names match
python3 -m pytest wasm/test --headed              # watch HamClock in the browser as they run
```

- **`test_devserver.py`** tests `devserver.py` on its own: the relay's rules and a round trip, the
  backend proxy (including `Remote_Addr` and IPv4 first), UDP, and the RESTful port. It runs
  `devserver.py` under `fakenet.py`, which answers name lookups and connections from a table, so
  nothing leaves the computer.
- **`test_boot.py`** starts HamClock and checks that it answers, read the settings it was given,
  drew its screen and asked its backend for data, and that the page had no errors.
- **`test_hctest.py`** runs part of the pre-existing `ESPHamClock/test/hctest.py`: its smoke test
  and the menus reached from the screen's fixed places, each opened and closed. Its report is
  `wasm/test/out/hctest/report.html`. The full suite is `hctest.py`'s own command line.

The HamClock tests share one HamClock, started once (most of the time a run takes): W1AW at FN31 with
a mock backend (`hctest.py`'s, with a few more countries), on free ports, so they don't disturb a
HamClock you're running. They talk to it only through its RESTful API, so the same tests run
against other ports too:

```sh
python3 -m pytest wasm/test --target native       # a native ESPHamClock/hamclock-web-800x480
python3 -m pytest wasm/test --target url --url http://pi.local:8080    # a HamClock already running
python3 -m pytest wasm/test --browser firefox     # the browser build in Firefox or webkit
```

`hamclock_targets.py` starts a HamClock for any of these, and only `wasm_target.py` knows about
`devserver.py` and the browser. Tests about the browser build itself are marked `wasm` and are
skipped for the others. Logs, screenshots of failures and `hctest.py`'s report go to `wasm/test/out`.

## How it works

### Threads and blocking

HamClock is written against an Arduino emulation layer (`ArduinoLib/`), and the `_WEB_ONLY` build
already draws into an in-memory framebuffer with no X11, so the port is mostly a browser version of
a few `ArduinoLib` classes. The unmodified tree compiles under Emscripten as it is; the changes are
about making it behave correctly.

HamClock blocks constantly: its main loop sleeps, every backend fetch connects and then reads line
by line, and several parts run their own threads. A browser's main thread can't block, so the
build links with `-sPROXY_TO_PTHREAD`. All of HamClock then runs in a Web Worker, where blocking
calls are allowed, and its `pthread_create()` calls get more workers from a pool. The browser's
main thread only draws the canvas and collects input. Threads share memory through
`SharedArrayBuffer`, which browsers enable only for a *cross-origin isolated* page: one served
from localhost or over HTTPS with `Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp`. `devserver.py` sends both; any other host would have
to as well.

### Backend requests

Every backend request goes through `WiFiClient`: `connect()`, a hand-written HTTP/1.0 request,
then line and byte reads. In the browser build, `connect()` to port 80, 443 or 8080 opens no
socket. `write()` collects the request, and the first read performs it with Emscripten's Fetch API
as a synchronous request (allowed because HamClock runs in a worker), to the backend through
`devserver.py`'s `/ohb` proxy. The reply is rebuilt as an HTTP/1.0 response with a correct
`Content-Length` and read through the usual buffer, so the callers' parsing is unchanged. The
backend protocol is unchanged too. Browsers don't let scripts set `User-Agent`, so it travels as
`X-HamClock-UA` and `devserver.py` restores it, which keeps the backend's statistics and version
checks working. It connects to the backend over IPv4 first, as native HamClock does (which uses
only IPv4), and over IPv6 if there's no IPv4 address or it doesn't answer within 5 seconds. On the
way back it passes the backend's `Remote_Addr` header, the public address it saw (this computer's),
which HamClock shows as its Public IP; over IPv6 that address would be too long for HamClock's
16-character field. Its local address, mask, gateway
and DNS show as 0.0.0.0: a page can't learn them. A failed request (network error, unreachable host) comes back as a failed read,
and HamClock shows the same messages it does natively.

Two browser quirks needed care. Safari and Firefox report a failed synchronous request twice,
which unbalances a counter in Emscripten's runtime and aborts the program; every fetch therefore
balances that counter itself, so HamClock keeps running while its server is stopped. And browsers
allow no timeout on a synchronous request, so a server that accepts a connection but never answers
holds that thread until the browser gives up.

HTTPS requests that HamClock makes with curl (`connectCommand()`) are fetched the same way. The
hams.at and Meshtastic APIs send no CORS headers, so the page asks `devserver.py` to fetch them
(`/xhttp/`), keeping curl's `-H` headers such as the hams.at API key. That proxy only fetches from
an allowlist of hosts, and only for this page: requests need the `X-HamClock-Proxy` header (other
sites can't send it without a preflight, which is refused), must be addressed to localhost on its
port (against DNS rebinding), and must not come from another origin.

### Display and input

`_WEB_ONLY` copies its drawing into `fb_stage` whenever something changed. `wasm_glue.cpp` exports
its address and a frame counter, and the page reads the pixels straight out of shared memory and
puts them on the canvas, skipping unchanged frames, so even 3200x1920 costs little.

Input goes the other way without locks. Calling into HamClock from the browser's main thread hangs
the page, because HamClock's threads can hold a mutex while waiting on that thread. So the page
only writes mouse, touch and key events into a ring buffer in shared memory, using atomics, and an
input thread in `wasm_glue.cpp` drains it and does exactly what `liveweb.cpp` does for a Live Web
client. Coordinates are converted from the canvas's size, so any build size and window size work.

### Links

`openURL()` stages the URL just as it does for a Live Web touch. The input thread passes it to the
page through a one-entry slot, again with atomics only, and the page opens it. Browsers only let a
page open a tab shortly after a click, so if HamClock took too long the page shows a small "HamClock
wants to open ..." bar instead, and clicking it opens the tab. Links Live Web would show in an
overlay get the same overlay; it relies on the `credentialless` iframe attribute to work under
cross-origin isolation, which only Chrome and Edge support, so other browsers open those links in
a new tab.

### Restarts

A program can't re-execute itself in a browser. `wasm_glue.cpp` installs `hamclock_restart_hook`,
as Vega does, so `ESP::restart()` works out the next run's arguments as usual and hands them over.
The hook notes `-K` and `-0` and raises a request the page watches for; the page saves
`~/.hamclock`, keeps the two flags in `sessionStorage` (never in the URL, where a bookmark would
reset settings every time) and reloads, and the next start gets them. Restoring a saved
configuration and "Reset to default configuration" restart this way. The build sets
`NO_UPGRADE`, `NO_SYSTEM_CONTROLS` and `NO_HAMCLOCK_CONTROLS`, which leave out the menu items a page
can't honour; reloading the page restarts HamClock.

### RESTful API

HamClock's RESTful server can't listen in a browser, so `devserver.py` listens on its port and
queues each request. A thread in `WiFiServer_wasm.cpp` collects them with a long poll to
`/rest/next`, straight from HamClock's own threads like the TCP relay, so the page's script, which
browsers slow down in background tabs, isn't in the path. `WiFiServer::available()` hands each
request to HamClock's unchanged `webserver.cpp` as a `WiFiClient` that reads the request and
collects the reply (a third kind of connection in `WiFiClient_wasm.cpp`), and the reply goes back to
`devserver.py` with `/rest/reply` when HamClock closes it. So `checkWebServer()` runs every command on
HamClock's main thread, as on the other ports, and commands this build leaves out (restart, exit,
upgrade) say so as they do there. Before starting HamClock the page asks `/rest/info` for the port
and passes it as `-e`, else `-e -1` as before.

`devserver.py` checks the `Host` header, so a web page you visit can't use the API through your
browser, hands a request only to a poll that is still connected (a tab closed mid-poll would
otherwise lose it), and answers 503 at once when no HamClock is polling. Dave's
`ESPHamClock/test/hctest.py` runs against the browser build through this API unchanged.

The launcher's HamClock menu shows HamClock's upload pages in the page's overlay, the one HamClock's
"embed" links use. A page from the RESTful port itself can't be framed there in every browser: the
HamClock page sends COEP, which requires every frame to send it too. So `devserver.py` also passes
those three pages and the seven commands they call (`get_adif.txt`, `set_adif`, `get_parks.txt`,
`set_parks`, `get_antennas.txt`, `list_antennas.txt`, `set_antennas`) to HamClock from the page's
own address, adding COEP like its own files, with the proxies' Host, Origin and Sec-Fetch-Site
checks. The launcher writes `open adif.html` to `devserver.py`'s input, and the page gets it as an
`open` event on `/events`; with no tab open, `devserver.py` says so and the launcher opens one with
`?open=adif.html`, which shows the page once HamClock runs.

### TCP relay and UDP

The DX Cluster, HamAlert and Nearby APRS panes keep a telnet-style connection open, and rigctld,
rotctld, flrig and gpsd use short TCP exchanges. Browsers can't open TCP connections, so
`WiFiClient::connect()` to any other port goes through `devserver.py`'s relay, over plain HTTP:

| Call | Request |
|---|---|
| `connect()` | `POST /tcp/open?host=H&port=P`, answered with a connection id or the reason it failed |
| `write()` | `POST /tcp/send?id=N` with the bytes |
| (background) | `GET /tcp/poll?wait=20000&ids=...`, answered as soon as data arrives on any connection, or after 20 s |
| `stop()` | `POST /tcp/close?id=N` |

One thread long-polls for all connections at once, so the relay uses a single browser connection
however many panes are open, and reads wait on a condition variable with the usual timeouts, so the
panes' login code works unchanged. When a connection ends, or the server goes away, reads see it
just as they would see a socket close, and the panes reconnect on their own schedules.

`devserver.py` applies the same page-only checks as for HTTPS. It connects to public addresses on
port 23 or 1024 and up, and to this computer and the local network (private addresses, and
100.64.0.0/10 for VPNs such as Tailscale) only on rigctld's, rotctld's, flrig's and gpsd's usual
ports, so the relay can't be used to reach other things on your network. `--tcp-allow HOST:PORT`,
which the launcher's Local Devices sets, permits others, matched by name or by address. A refused
address is logged once a minute, not at each of HamClock's retries. It connects only to the
addresses it checked, never looking the name up again, trying each in turn: `localhost` is often
`::1` first while a device listens on `127.0.0.1` only. A refused address moves on at once, and its
10 s connect limit is shared among the addresses. It allows 8 connections per page, closes a page's
connections when it hasn't polled for 60 s, and logs connections but never their data, so logins
stay out of the log.

UDP spots work the same way, receive only (`WiFiUdp_wasm.cpp`): `begin(port)` or
`beginMulticast(group, port)` asks for `POST /udp/open`, a thread per socket collects packets with
`GET /udp/next?wait=20000` (each as a 4-byte length, the sender's IPv4 address, then the packet,
untouched, since WSJT-X's are binary) and queues them, so `parsePacket()` and `read()` return at
once as `dxcluster.cpp` expects, and `stop()` sends `POST /udp/close`. `devserver.py` binds a port
to 127.0.0.1, or to all addresses with `--udp-lan`; a multicast group it joins on all interfaces,
sharing the port with other programs in the group, as multicast is for. It keeps up to 500 packets
for a page that's slow to collect, closes a page's sockets after 60 s without a poll, and hands a
port held by a tab that went away to a new one. Since HamClock wouldn't notice a UDP socket that
stopped delivering, the thread opens it again if `devserver.py` closed it, as after the browser
paused the tab. The sending side is used only for NTP, which the browser build doesn't use
(`NO_NTP`), so it fails. Opens, failures, closes and each socket's first sender are logged, never
packets.

WebSockets were the obvious alternative, but a WebSocket's messages arrive on its thread's event
loop, and HamClock's threads never return to theirs. Long-polling with synchronous requests suits
a program that blocks, and needs nothing beyond Python's standard library.

### The page and its server

- **Settings:** `~/.hamclock` is mounted on Emscripten's IndexedDB file system. The page loads it
  before HamClock starts and saves it a quarter of a second after HamClock writes a file there, as well
  as every 30 seconds and when the tab closes, so settings and cached maps survive reloads. HamClock's
  file calls from its threads all run on the page's thread, so the page notices them by wrapping
  `FS.close`. The save when the tab closes can't be relied on alone: it doesn't get to finish if the
  tab navigates away. Settings are per browser and per address.
- **One tab at a time:** two running copies would overwrite each other's settings, so the page
  starts HamClock only once it holds a Web Lock. A second tab says so, and starts by itself when the
  first one closes.
- **Watching the server:** the page keeps a Server-Sent Events connection to `devserver.py`. When
  the server stops (Ctrl-C, or Stop in the launcher) it tells the page first, and the page saves
  settings and covers itself with a notice saying how to start it again. If the connection simply
  drops for more than 3 seconds, the page says it can't reach the server. Meanwhile HamClock keeps
  running, as it would through a network outage, and the notice goes when the server is back. If a
  different build is served when it returns, the tab saves its settings and reloads.
- **HamClock's output:** everything HamClock prints reaches the browser console. When the launcher
  asks for it, the page also sends it to `devserver.py`, which shows it in the launcher's window.
  The page's own notes, such as how long the browser paused it, always go there, marked `PAGE:`.
- **Paused tabs:** the page ticks every 5 seconds and notes a gap of more than 90 seconds (hidden
  tabs' timers may run only once a minute without being paused). `devserver.py` closes the relay
  connections of a page that hasn't polled for 60 seconds, saying so once, and doesn't log the 410
  replies HamClock's first sends on them get when it wakes.
- **Keep Screen On:** a Screen Wake Lock, asked for when the server's settings on `/events` say so
  (the launcher changes them while running, through `devserver.py`'s standard input) or the URL has
  `?awake=1`. Browsers drop the lock whenever the tab is hidden, so the page takes it again each
  time it shows, and if the browser refuses it, tries again on the next click. Browsers offer it
  only at localhost or https.
- **Platform details:** WiFi always reads as connected, the time comes from the browser's clock
  rather than NTP, and the status line shows "Web browser" in place of an IP address.

### Build output

Each size is `hamclock.wasm` (all of HamClock's C++; 9 to 10 MB with HamClock's default `-g`, 1.7
to 2.6 MB after stripping, about 625 KB gzipped at 800x480) and `hamclock.js` (about 300 KB, 80 KB
gzipped), Emscripten's generated JavaScript that loads the wasm, starts its threads, provides the
files, clock and output HamClock expects, and implements the Fetch API. Never edit `hamclock.js`:
the next build replaces it. The size works as for native builds (`-D_CLOCK_WxH`); app coordinates
stay 800x480 and only the framebuffer, fonts and maps scale.

### Emscripten versions

6.0.3 is the tested version, and the only one `build_all.sh` accepts. 3.1.51 and 5.0.7 also work with
CMake directly. Avoid 6.0.1 and 6.0.2: they hand the
browser request bodies as views onto shared memory, which browsers refuse to send, so the TCP
relay's writes fail. Versions after 6.0.3 need an LLVM newer than the current release, so they
weren't linked here. From 7.0, libc++ stops including some headers indirectly, which
`passwords.cpp`'s `<stdlib.h>` include takes care of.

## Known limitations

- **No Live Web:** a page can't listen on ports. The RESTful API works through `devserver.py`
  (see above), but Live Web, which uses its own WebSocket server, doesn't.
- **No hardware:** I2C/GPIO sensors, a serial (NMEA) GPS and the KX3's GPIO link aren't available;
  a GPS works through gpsd.
- **gpsd gives the location, not the time:** the build's `NO_NTP` setting makes HamClock always take
  the time from the computer's clock, so Setup's "use gpsd for time" has no effect.
- **No system controls:** upgrade, Reboot/Shutdown computer and Restart/Exit/Factory reset
  HamClock are left out of the menus. Reload the page to restart; clear the site's data to reset.
  Restarts HamClock makes itself, such as restoring a saved configuration, work.
- **Hidden tabs pause:** see Run above. Keep Screen On helps a HamClock display, but a tab hidden
  behind others can still be paused.
- **Safari** may report that a pop-up was blocked when HamClock opens a link. Clicking the
  address bar again opens the page.

## Ideas

- **Hosting:** the page could be served by a backend itself, which avoids the local server for
  everything but the relay. A hosted relay would make connections, and carry logins, on every
  user's behalf, so it would need thought.
- **Installing:** a web app manifest and service worker would let it be installed on a home screen,
  such as an iPad's, and start offline with cached maps.

## More

[hamclock-wasm](https://github.com/huberthickman/hamclock-wasm) has test builds and the detailed
notes and test records this guide summarizes.
