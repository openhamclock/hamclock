# HamClock for Pebble

A watch app with the same six screens as the Apple Watch app (`../ios/Watch`), for the Core Devices watches
(Pebble 2 Duo, Pebble Time 2, Pebble Round 2) and the earlier Pebble Time, Time Round and Pebble 2. One `.pbw`
covers all six. See `DESIGN.md` for the plan it follows.

| Screen | Shows |
| :--- | :--- |
| Satellite Scope | The pass on a sky dome, where the satellite is now, and a countdown to rise or set |
| Next Passes | The next passes of your satellites within a day: rise time, highest elevation, direction, length. Select one to see it on the scope |
| Space Weather | Solar flux, sunspots, Kp, X-ray class, NOAA's R/S/G levels and the Kp forecast |
| HF Bands | HamQSL's day and night conditions for 80 to 10 m |
| On The Air | The newest POTA, SOTA and other activations |
| Live Spots | PSK Reporter: who heard stations in your grid square in the last half hour, by band |

On every screen, Select gets new data. The watch keeps the last data it got, to show without the phone.

## Install

There is no separate HamClock phone app: the `.pbw` holds both the watch app and the part that runs in the
Pebble phone app, and the Pebble app installs both.

1. Pair the watch with the Pebble phone app (the Core Devices Pebble app, or the Rebble one for older watches).
2. On the phone, download `HamClock-Pebble-<version>.pbw` from the Assets of the latest
   [release](https://github.com/openhamclock/hamclock/releases).
3. Open it with the Pebble app. On Android, tap the downloaded file. On iPhone, open it from Safari's downloads
   or the Files app, tap Share and choose Pebble.
4. The Pebble app installs HamClock on the watch; it is in the watch's app menu.
5. Optional: in the Pebble app, open HamClock's settings (the gear by HamClock in the watch apps list) to choose
   screens and satellites, or to enter a grid square instead of using the phone's location. Allow the Pebble app
   to use your location if you don't enter one.

To update, install the newer `.pbw` the same way.

## How it works

- `src/pkjs/` runs in the Pebble phone app. It downloads the same files from HamClock's data server as the
  Apple Watch app, works out satellite passes, and sends the watch short rows of text.
  - `sat_math.js` is HamClock's own orbit code (`../ESPHamClock/P13.cpp`) and the Apple Watch's pass finder
    (`../ios/Watch/Shared/hc_passes.cpp`) in JavaScript, so the times match HamClock.
  - `parsers.js` takes the same values from the server's files as `../ios/Watch/App/SpaceWeather.swift` and
    `Spots.swift`.
  - `config.js` is the settings page: screens, satellites, grid square, data server. It is a small page of its
    own because pebble-clay (last updated 2022) does not support the new watches.
- `src/c/` is the watch app: `main.c` (menu, messages, storage) and `screens.c` (the six screens, laid out
  for square and round screens, color and black and white).

The location comes from the phone, or from the grid square in the settings. Live Spots sends the first four
characters of the grid square to the data server; nothing else about you is sent.

## Build and test (Linux, macOS or WSL)

```sh
node --test pebble/test/*.test.mjs   # parsers, orbits and the settings page
python3 -m venv ~/pebble-venv && ~/pebble-venv/bin/pip install pebble-tool uv
export PATH=~/pebble-venv/bin:$PATH
yes | pebble sdk install latest
cd pebble && pebble build               # build/pebble.pbw, for all six watches
pebble install --emulator emery         # or flint, gabbro, basalt, chalk, diorite
pebble emu-app-config --emulator emery  # the settings page, in a browser
pebble install --phone 192.168.1.20     # a real watch: turn on Developer Connection in the Pebble app, use the IP it shows
```

The `Pebble app` workflow runs the tests and the build on GitHub's Linux machines. The Release workflow runs it too
and attaches `HamClock-Pebble-<tag>.pbw` to the release (`v4.35.0` and its betas give app version 4.35.0).

## Not done yet

- Not tried on a real watch: Bluetooth timing, and the B/W screens in daylight.
- A watch face or complication with the next pass (the Apple Watch has one).
- Publishing in the Pebble app store.
