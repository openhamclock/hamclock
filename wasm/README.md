# HamClock in a web browser (WebAssembly)

The HamClock client (`../ESPHamClock`, its `_WEB_ONLY` build) compiled with
[Emscripten](https://emscripten.org) to WebAssembly and drawn into a canvas on a web page. A small
local Python server gives the page the headers browsers need for HamClock's threads, and passes
its connections on to the backend and to the services browsers can't reach directly.

- `wasm_glue.cpp`: the C++ entry points the page calls: the framebuffer, a lock-free input queue
  drained by an input thread, links going out, and restarts (through `hamclock_restart_hook`, as
  Vega does). Built by the `hamclock-wasm` targets only.
- `index.html`: the page: canvas, mouse, touch and keyboard, links, saved settings, and notices
  when its server stops or HamClock is open in another tab.
- `devserver.py`: the local server, Python standard library only. It serves the page with the
  COOP/COEP headers `SharedArrayBuffer` needs, proxies the backend, fetches third-party HTTPS APIs
  (hams.at, Meshtastic), and relays the TCP connections browsers can't make (HamAlert, DX
  clusters, APRS-IS). It listens on 127.0.0.1 only, unless told otherwise.
- `launcher.py`: an optional window (Python with tkinter) to choose a size and a backend, start
  and stop HamClock, and see its output.
- `build/`: build output, ignored by git.

## Prerequisites

- [Emscripten](https://emscripten.org/docs/getting_started/downloads.html) 6.0.3 (the tested
  version), plus `make` and Python 3:

  ```sh
  git clone https://github.com/emscripten-core/emsdk.git ~/emsdk
  ~/emsdk/emsdk install 6.0.3 && ~/emsdk/emsdk activate 6.0.3
  ```

- To run it: Python 3, and a recent Chrome, Edge, Firefox or Safari (15.2 or later). The launcher
  also needs tkinter, which the [python.org](https://www.python.org/downloads/) installers for
  macOS and Windows include. Homebrew's Python needs `brew install python-tk`, and Linux
  distributions package it separately (`python3-tk`).

## Build

From `ESPHamClock/`, in a shell where Emscripten is set up:

```sh
source ~/emsdk/emsdk_env.sh
make hamclock-wasm-800x480                 # or -1600x960, -2400x1440, -3200x1920 (hamclock-wasm = 800x480)
make hamclock-wasm-all-with-launcher       # all four sizes, stripped, plus launcher.py
```

- Each size goes to `wasm/build/<size>/`: `hamclock.js`, `hamclock.wasm`, `index.html` and
  `devserver.py`. The all-sizes target also puts `launcher.py` in `wasm/build/`, so that folder
  can be copied to another computer as it is.
- These targets pick Emscripten's compilers themselves, and stop at once if Emscripten isn't set
  up.
- Building a different size cleans first, since all sizes share the object files in
  `ESPHamClock/`. So does a native build after a browser one.

## Run

With the launcher:

```sh
python3 wasm/launcher.py                   # macOS and Linux
py wasm\launcher.py                        # Windows (python3 there usually opens the Microsoft Store)
```

Choose a size and a backend (Open HamClock Backend, hamclock.com, or your own host:port), then
**Start HamClock**: HamClock opens in your default browser, and the window shows HamClock's output.
**Stop HamClock** stops the server; the browser tab says so, and carries on if you start it again.
Sizes that haven't been built are greyed out.

Or run a size's server yourself and open http://localhost:8000/:

```sh
python3 wasm/build/800x480/devserver.py
python3 wasm/build/800x480/devserver.py --backend-url http://myserver.example.com:80
```

`python3 devserver.py --help` lists its options, such as `--port`, `--tcp-allow` to let the relay
reach a host on your own network, and `--no-tcp` to turn the relay off.

Settings are kept in the browser (IndexedDB), per browser and per address, so they survive
reloads and restarts. HamClock runs in one tab at a time: a second tab waits until the first is
closed.

## Known limitations

- **No UDP,** so the DX Cluster pane's WSJT-X and other UDP spot sources don't work.
- **No servers:** a page can't listen on ports, so there's no RESTful API or Live Web.
- **No hardware:** I2C/GPIO sensors aren't available.
- **No system controls:** upgrade, Reboot/Shutdown computer and Restart/Exit/Factory reset
  HamClock are left out of the menus. Reload the page to restart; clear the site's data to reset.
  Restarts HamClock makes itself, such as restoring a saved configuration, work.
- **Local devices through the relay are untested:** rigctld, rotctld, flrig and gpsd usually run on
  your own computer or network, which the relay only reaches with `--tcp-allow`.
- **Safari** may report that a pop-up was blocked when HamClock opens a link. Clicking the
  address bar again opens the page.

## Documentation

- [hamclock-wasm](https://github.com/huberthickman/hamclock-wasm): design notes (how the
  framebuffer, input, links, restarts, proxy and TCP relay work), the Emscripten versions tried,
  and test builds.
