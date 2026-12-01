# HamClock in a web browser (WebAssembly)

The same HamClock client, compiled with [Emscripten](https://emscripten.org) and drawn into a
canvas on a web page. This folder holds the parts that aren't C++:

| File | What it is |
|---|---|
| `index.html` | The page: canvas, mouse and keyboard, links, saved settings, status notices |
| `devserver.py` | A small local server (Python standard library only): the headers browsers need for HamClock's threads, a proxy to the backend, and a relay for the TCP connections browsers can't make (HamAlert, DX clusters, APRS-IS) |
| `wasm_glue.cpp` | The C++ entry points the page calls: the framebuffer, a lock-free input queue drained by an input thread, links going out, and restart requests. Built by the `hamclock-wasm` targets only |
| `launcher.py` | An optional window (Python with tkinter) to choose a size and a backend, start and stop HamClock, and see its output |

## Build

Install Emscripten (6.0.3 is the tested version), then from `ESPHamClock/`:

```sh
source ~/emsdk/emsdk_env.sh
make hamclock-wasm-800x480                 # or -1600x960, -2400x1440, -3200x1920
make hamclock-wasm-all-with-launcher       # all four sizes, stripped, plus launcher.py
```

Each size goes to `wasm/build/<size>/` with `index.html` and `devserver.py`; the all-sizes target
also puts `launcher.py` there, so `wasm/build/` can be copied elsewhere as it is. `build/` is
ignored by git. Building a different size cleans first, because all sizes share the object files in
`ESPHamClock/`.

## Run

```sh
python3 wasm/build/800x480/devserver.py                  # then open http://localhost:8000/
python3 wasm/launcher.py                                  # or use the launcher (Windows: py)
```

`devserver.py` listens only on 127.0.0.1 unless told otherwise. `python3 devserver.py --help` lists
its options, such as `--backend-url` for another backend.

## Not available in a browser

UDP (WSJT-X spots), the RESTful API and Live Web servers, I2C/GPIO sensors, and upgrading,
rebooting or shutting down the computer. Restart reloads the page.

More detail, design notes and test builds: https://github.com/huberthickman/hamclock-wasm
