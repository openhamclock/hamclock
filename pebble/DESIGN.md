# HamClock Pebble App — Design & Implementation Plan

## Goal Description

Build a standalone Pebble watchapp (`pebble/`) for the three new Core Devices Pebble watches plus the 64 KB-RAM classic Pebble models, distributed as a single `.pbw` bundle via the Pebble app store, mirroring the core features of [`ios/Watch`](../ios/Watch):

| Watch | SDK Platform | Display |
| :--- | :--- | :--- |
| Pebble 2 Duo | `flint` | B/W (2-color), 144 × 168 |
| Pebble Time 2 | `emery` | 64-color, 200 × 228 |
| Pebble Round 2 | `gabbro` | 64-color, 260 × 260 (round) |
| Pebble Time / Time Steel | `basalt` | 64-color, 144 × 168 |
| Pebble Time Round | `chalk` | 64-color, 180 × 180 (round) |
| Pebble 2 (HR / SE) | `diorite` | B/W (2-color), 144 × 168 |

*Excluded:* original 2013 Pebble / Steel (`aplite`, 24 KB RAM).

No changes to the iOS, Android, or ESPHamClock codebases are required. All configuration lives inside the Pebble companion app via PebbleKit JS.

## Key Architectural Choices

1. **Standalone (no mobile app coupling):** Mirrors `ios/Watch` (which only synced `watch_satellites` and `watch_screens` from the iPhone). Users configure settings inside the Pebble companion app.
2. **Satellite math in PebbleKit JS (phone side):** Rather than porting `ESPHamClock/P13.cpp` to constrained watch C, JS computes upcoming passes and sky-dome track points and sends compact integers over `AppMessage`. The watch only renders and interpolates.
3. **Phased scope:**
   - **v1:** `Space Wx`, `HF Bands`, `On The Air`, `Live Spots` + `pebble-clay` settings + unit tests + emulator verification.
   - **v2 (follow-up):** `Passes` + `Scope` sky dome + satellite orbit math in PebbleKit JS.
4. **Settings page:** `pebble-clay` (generates a native-looking config UI inside the Pebble companion app from a JSON schema, bundled directly in the `.pbw` with no external hosting).
5. **Location:** Phone GPS (`navigator.geolocation`) with manual Maidenhead grid override in settings.
6. **Target platforms:** `["basalt", "chalk", "diorite", "emery", "flint", "gabbro"]`.
7. **Watchface / complication:** Deferred (the Apple Watch widget `NextPassWidget.swift` maps to a separate Pebble watchface or watchface plugin later).

---

## Architecture

```mermaid
flowchart LR
    subgraph Server["HamClock Backend"]
        S1["solarflux-99.txt, ssn-31.txt, kindex.txt"]
        S2["xray.txt, noaaswx.txt, hamqsl-cond.csv"]
        S3["ONTA/onta.txt (+ iota, xonta)"]
        S4["fetchPSKReporter.pl?ofgrid=..."]
        S5["esats/esats.txt (v2)"]
    end

    subgraph Phone["Pebble Companion App (PebbleKit JS)"]
        JS["src/pkjs/index.js"]
        CFG["Clay Settings Page"]
        LOC["Geolocation / Grid Override"]
        SAT["Orbit / Pass Calculator (v2)"]
        STORE["localStorage (cache + settings)"]
    end

    subgraph Watch["Pebble Watchapp (C)"]
        MSG["AppMessage Router"]
        DATA["Compact In-Memory State"]
        UI["Window / Screen Switcher"]
    end

    Server -- "HTTPS GET" --> JS
    CFG -- "webviewclosed" --> JS
    LOC --> JS
    JS <--> STORE
    JS --> SAT
    JS -- "AppMessage (compact dicts)" --> MSG
    MSG -- "CMD_REQUEST(screen)" --> JS
    MSG --> DATA --> UI
```

### Data Sources & Caching (JS side)

Same endpoints as [`SpaceWeather.swift`](../ios/Watch/Shared/SpaceWeather.swift), [`Spots.swift`](../ios/Watch/App/Spots.swift), and [`WatchSettings.swift`](../ios/Watch/Shared/WatchSettings.swift), defaulting to `https://ohb.hamclock.app/ham/HamClock/` (configurable in Clay settings):

| Data | Endpoint(s) | Refresh TTL | Payload sent to watch |
| :--- | :--- | :--- | :--- |
| Space Wx + HF Bands | `solar-flux/solarflux-99.txt`, `ssn/ssn-31.txt`, `geomag/kindex.txt`, `xray/xray.txt`, `NOAASpaceWX/noaaswx.txt`, `hamqsl/hamqsl-cond.csv` | 10 min | Single dict: `sfi`, `ssn`, `kp_x10`, `kp_fc_x10`, `xray_str`, `storms_str`, `bands_packed` (4 × 2 ratings) |
| On The Air | `ONTA/onta.txt` (+ optional `iota_spots.txt`, `xonta_spots.txt`) | 2 min | Up to N=12 newest deduped activations (call, MHz×1000, prog, ref, mode, age min) |
| Live Spots | `fetchPSKReporter.pl?ofgrid=<GRID4>&maxage=1800` | 5 min | Grid string + up to 12 bands sorted busiest-first (band, count, farthest km) |
| Satellites / Passes *(v2)* | `esats/esats.txt` | 6 hr (TLEs), recompute on demand | Next passes within 24h for configured satellites (default `ISS`, `SO-50`, `RS-44`) |
| Scope Track *(v2)* | Computed from cached TLE in JS | On pass selection / every 15s while open | Selected sat name, live `az`, `el`, rise/set ts, packed track points (`int8[2*N]`) |

### `AppMessage` Contract

Conservative buffer sizes (`app_message_open(512, 128)`) for reliable Bluetooth delivery and low RAM across all six targets:

- **Watch → JS:**
  - `MSG_TYPE = 0`: `CMD_FETCH_SCREEN` (`screen_id`, optional `sat_index`)
  - `MSG_TYPE = 1`: `CMD_READY` (sent once after watch initializes)
- **JS → Watch:**
  - `MSG_TYPE = 10`: `WEATHER` (Space Wx + HF Bands + timestamp)
  - `MSG_TYPE = 11`: `ONTA_RESET` / `ONTA_ITEM` (index, count, packed row string)
  - `MSG_TYPE = 12`: `LIVE_RESET` / `LIVE_ITEM` (grid, index, count, band, count, km)
  - `MSG_TYPE = 13`: `PASSES_RESET` / `PASS_ITEM` *(v2)*
  - `MSG_TYPE = 14`: `SCOPE` *(v2)*
  - `MSG_TYPE = 15`: `SETTINGS` (ordered screen ID bytes)
  - `MSG_TYPE = 99`: `ERROR` (short message string)

### Watch UI & Navigation

- **Navigation:** Home `MenuLayer` listing enabled screens in configured order (with live subtitle preview on `Space Wx`), pushing each screen window on `Select`. Zero button ambiguity on Pebble hardware; `Select` refreshes inside a screen (`Back` returns to the menu).
- **Platform layout adaptation:**
  - `PBL_IF_ROUND_ELSE(round, rect)` for `gabbro` (260 × 260) and `chalk` (180 × 180): centered menu focus (`menu_layer_set_center_focused`), insets so text does not clip at round edges.
  - `PBL_IF_COLOR_ELSE(color, bw)` for `flint` and `diorite` (B/W 144 × 168): high-contrast black/white/outlined badges for Good/Fair/Poor ratings; color watches (`emery`, `basalt`, `gabbro`, `chalk`) use green/yellow/red matching [`WeatherView.swift`](../ios/Watch/App/WeatherView.swift).
  - Dynamic layout from `layer_get_bounds(window_layer)` everywhere — no hardcoded dimensions.

---

## Proposed Files (`pebble/`)

### v1
- `pebble/package.json` — Pebble manifest (`sdkVersion: "3"`, `targetPlatforms: ["basalt", "chalk", "diorite", "emery", "flint", "gabbro"]`, `capabilities: ["location", "configurable"]`, `messageKeys`).
- `pebble/wscript` — Standard Pebble waf build script.
- `pebble/src/c/main.c` — App init/deinit, `AppMessage` setup, persistent cache (`persist_write_*`), root launcher `MenuLayer`.
- `pebble/src/c/data.h` & `pebble/src/c/data.c` — Fixed-size C structs for Space Wx, HF Bands, ONTA (max 12), Live Spots (max 12); `AppMessage` parser & request helpers.
- `pebble/src/c/ui_weather.c` — `Space Wx` and `HF Bands` windows (with HamQSL credit).
- `pebble/src/c/ui_spots.c` — `On The Air` and `Live Spots` `MenuLayer` windows with refresh on `Select`.
- `pebble/src/pkjs/index.js` — PebbleKit JS entry (`ready`, `appmessage`, Clay hookup, geolocation + grid calculation, HTTP fetch/parse, `localStorage` cache, serialized `AppMessage` send queue).
- `pebble/src/pkjs/config.js` — Clay JSON config schema (enabled screens & order, satellite list, optional backend URL, optional manual Maidenhead grid override).
- `pebble/test/parsers.test.mjs` — `node --test` unit tests for JS parsers & Maidenhead grid math, cross-checked against [`watch_data_test.swift`](../ios/test/watch_data_test.swift).

### v2 (follow-up)
- `pebble/src/c/ui_sats.c` — `Passes` list and `Scope` sky dome (`Layer`).
- `pebble/src/pkjs/sat_math.js` — Satellite pass & look-angle calculator.

---

## Verification Plan

### Automated Tests
1. **JS parser unit tests** (system `node`, zero extra deps):
   ```bash
   node --test pebble/test/parsers.test.mjs
   ```
2. **Pebble build for all 6 targets:**
   ```bash
   cd pebble && pebble build
   ```

### Manual Verification
1. Install & launch in emulators (all 3 new targets + classics, especially `chalk` 180×180 for tightest round layout):
   ```bash
   pebble install --emulator flint
   pebble install --emulator emery
   pebble install --emulator gabbro
   pebble install --emulator chalk
   ```
2. Capture and inspect `pebble screenshot` across all screens on rect/round and color/B&W targets.
3. Open Clay settings via `pebble emu-app-config`, change screen order / backend URL / manual grid, save, and confirm watch updates immediately.
4. Sideload `.pbw` to physical hardware when available to verify real Bluetooth `AppMessage` latency and reconnect behavior.

## Items to Confirm During Setup
- Install `uv` and `pebble-tool`, then `pebble sdk install latest` (not yet installed on dev machine).
- Confirm `pebble-clay` compatibility with `pebble-tool` v5 (fallback: tiny inline `data:` URI HTML page).
- Confirm `gabbro` emulator availability in the latest SDK release.

---

## Implementation notes (what was built, and where it differs)

Built in one go, v1 and v2 together: all six screens, the settings page, tests, and emulator runs on all six
targets. See `README.md`.

- **Settings page:** `pebble-clay` 1.0.4 (2022) fails the build: its C part supports only aplite, basalt, chalk,
  diorite and emery, not flint or gabbro. `src/pkjs/config.js` is the fallback named above: a small page opened
  as a `data:` URI that closes at `pebblejs://close#<JSON>`, or at the `return_to` address the SDK's
  `pebble emu-app-config` passes. Screen order is fixed (the Apple Watch order); the page picks which to show.
- **Satellite math:** `src/pkjs/sat_math.js` translates `ESPHamClock/P13.cpp` and `ios/Watch/Shared/hc_passes.cpp`
  line for line (in doubles), and `test/sat_math.test.mjs` checks it against the same SGP4 times as
  `ios/test/passes_test.cpp`.
- **`AppMessage` contract:** simpler than the table above. Every list is rows of text,
  `title|right|subtitle|color`, sent one per message with `SCREEN`, `INDEX` and `COUNT`, plus one status line per
  screen (shown in the menu and at the top of lists). The scope gets the pass's rise and set times and 32
  track points (`az/2, el` bytes); the watch draws the track and moves the satellite along it with its own clock,
  so no messages are needed while it is open. `@<unix time>` in any text is shown in the watch's 12 or 24 hour
  style. The watch asks for a screen again (`TYPE` 10) when it opens and on Select; there is no TTL cache.
- **Storage:** the watch keeps each screen's status and first 6 rows, and the scope, in persistent storage
  (well inside 4 KB), so it shows the last data without the phone.
- **Memory:** about 12 KB of an app's 64 KB on every target.
- **Watchface / complication:** still deferred.
