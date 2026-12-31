# HamClock Release Notes

## Unreleased
- add native Windows installer (`HamClock-Setup.exe`) and tests:
  - run HamClock as a regular Windows program with installer built in CI on x64 and ARM
  - title window `HamClock`, accept COM port names for NMEA GPS, and fix WSJT-X multicast
  - add automated tests for WSJT-X and simulated serial GPS on Linux and Windows
- add Linux packages (`.deb` and `.rpm`, amd64 and arm64) and signed apt and dnf repositories
- add iOS/iPadOS and Apple Watch app:
  - full iOS/iPadOS wrapper with pinch-zoom, draggable settings gear, startup watchdog, and display resolution setting
  - Apple Watch companion app with satellite passes, space weather, HF band conditions, On The Air, and Live Spots
  - remove automatic diagnostics upload and default to big dialogs
  - add TestFlight workflow (`ios.yml`) integrated into `release.yml`, attaching the unsigned `.xcarchive` to GitHub releases
  - update `privacy-policy.md` for iOS/iPadOS, Apple Watch, Windows, and data retention
- add WebAssembly (browser) build (`wasm/`), server, launcher, and release zip bundle:
  - add RESTful API support via `devserver.py` and launcher menu for upload pages and REST settings
  - reach local/network `rigctld`, `rotctld`, `flrig`, and `gpsd` via relay (tries each resolved address)
  - add UDP spots for the DX Cluster pane (WSJT-X, JTDX, loggers)
  - download VOACAP maps in the browser build; start VOACAP on tap without freezing the display
  - notify when the browser pauses HamClock and add Keep Screen On option
  - save settings immediately after HamClock writes them
  - extract Wasm `WiFiClient` backend, add pytest test suite (run in CI), and add manual Microsoft Store MSIX build via `wasm.yml`
  - remove Post diagnostics
- add user-selectable display resolutions (`1600x960`, `2400x1440`, `3200x1920`) for Android and Vega (default `1600x960`)
- add Live Spots watch mode to show spots for any callsign other than DE (keeps Grid mode, updates without re-fetching, fetches on background thread)
- smooth satellite footprint updates without repainting the map and animate satellite paths with marching dashes
- add NA Time Zones map grid and Big dialogs menus
- add ONTA region (continent) spot filtering and Map badges setup option
- move map hover bar below badges; skip fetching Fires while badges are hidden and erase glyphs when turned off
- show release notes when tapping version on `NO_UPGRADE` builds
- add Android battery percentage overlay, `.debug` applicationId suffix, live DE refresh via REST, and arrow pointer on Fire OS 6+
- hide Android run-in-background option on Android 12+ (API 31+)
- update Santa tracking to follow the NORAD route with a new sleigh and reindeer image
- improve responsiveness and offline resilience:
  - download backend data on a background thread and cap map sweep to 15 ms per loop
  - bound DNS lookups, use cached files/maps while the backend is unreachable, and keep the last good weather when rate limited
  - fix main loop throttle, drop explicit `-t` CPU flags on Android/Docker, and retry stale Aurora data sooner
  - draw solid spot paths with longer chords and send full live web frame when an update is too wide
- show `Yes` for `ADIF?` and `I2C file?` in Setup so a tap can turn them off
- fit the city name bar to the name length
- fixes:
  - black patch left on the map where the info box was
  - `dxpeds` zero-initialization and `freeDXPeds` / `checkActiveDXPeds` memory bugs
  - `plotfb` clipping so off-screen text cannot wrap
  - NCDXF Spc Wx menu selection
  - Linux WiFi dBm reading
  - `-O2` UB in `doReboot()` / `doExit()`
  - `wsServer` setting up the connection table more than once
- remove deprecated `dashboard.html`
- unify release workflow, platform versioning, grouped download links, and CI/security updates:
  - enable Git LFS checkout in `release.yml` for the User Guide PDF; fail release on Wasm and Vega build errors; add Vega accessibility lint fixes
  - add `NO_POST_DIAGS` and consolidate platform macros, capability defaults, and `ArduinoLib` hooks (`NO_MAIN`, `VIRTUAL_MAC`, `hamclock_connect_http_hook`)
  - add Trivy container scan workflows (`apk upgrade` in Dockerfile; skip released image scan in forks) and drop unused `libx11-dev` from Dockerfile
  - trim CI compile matrices, add path filters, cancel superseded push runs, use `--no-daemon` for Gradle, and upgrade actions to avoid Node 20 deprecation warnings

## v4.34.0
- Amazon Fire TV Vega OS
- Podman support
- new Android settings
- Next Up pane & ADIF upload
- mode on tune & new-park flag
- geomag in DX cluster pane
- better OTA/POTA spot matching
- ONTA all bands & long calls
- RFC 6762 mDNS support
- sibling menus in info panes
- preset Android DE via GeoIP
- Fire TV arrow pointer
- fix PSKR band/age & map holes
- fix GPSD & rotctld title
- fix Android save & update

## v4.33.0
- Android/Google TV support
- both Physical and Terrain maps
- POTA schedules
- get local aprs in REST
- embed Wind in HamClock
- ADS-B button on all maps
- align clouds and wx map buttons
- factory reset
- Upgrade detect in Android
- fix broken chars in lat/lon
- fix poss. Android crash in sleep
- fix pointer config select on TV
- fix various display refresh issues
- fix crash on empty dxped/cntst
- fix wx wind speed units

## v4.32.0
- new Android support
- Amazon fire tablets/tv
- new fire wx/fires monitoring
- new marine, quake monitoring
- ADB/windy access changes
- spots for 4, 630, 2200
- HamQTH lookups
- open User Guide
- panels forward/back
- ONTA improvements and fixes
- disable spots on maps
- touchscreen paste
- password visibility toggle
- special chars in passwords
- fix cancel button on de/dx
- fix clock redraw over de/dx menus

## v4.31.0
- new APRS monitoring
- new HAB monitoring
- new HamAlert monitoring
- new band activity pane
- more ONTAs and highlights
- update X-ray sat to GOES-18
- add 630m spots
- touchscreen fixes for ok/cancel
- touchscreen fixes for tooltips

## v4.30.0
- new WEFAX on wx maps
- new future eclipses
- new panel categories
- new IOTA in OTA
- new IOTA in DXCluster
- toggle UTC to local time
- lightning limit of 9999
- storm trajectory on all projections
- fix vertical position of call sign
- fix disappearing icons

## v4.29.0
- country lines on maps
- US state lines on zoomed maps
- Canadian province lines on maps
- clean stray pixels in status
- snappier refresh of sat tracks
- fix magnetic bearing display issue
- fix various cyclon display issues

## v4.28.0
- Add Sat Alerts via Hams.at
- Add plane icon to launch to ADSB
- Add Planets Display in Setup
- Add POTA spot support
- Add proton data plots
- Add Meshtastic watch support
- improve display refresh performance
- improve icons
- fix storms on non-mercator maps

## v4.27.0
- new netlogger panel
- new space launches pane
- new hamqsl band conditions
- new sats skyview with stars
- freq, mode, doppler for sats
- url support in motd
- fix #189 tropics in zoom
- fix #193 band value display
- fix init/saved pos'n on some X
- fix fb0 mouse and key issues
- mbox icon disappears sometimes
- update tropics more frequently
- voacap timeout increase to 15s

## v4.26.0
- mobile dashboard on 8080:/dashboard.html
- update dxcluster connection retry
- center clicked on zoom map
- lightning uses config units
- fix DE format's OK button broken
- fix web-3200x1920 in alpine docker
- support sys admin messages
- ensure sat tracks on top
- support 4-char grid squares
- prelim support for tropo maps

## v4.25.0
- improve lightning icons
- fix UA missing in lightning
- tropical cyclone feature
- support save configuration
- allow unselect all
- better missing satellite

## v4.24.0
- fix maidenhead conversions in REST api
- show lightning strikes on maps
- directional antennas in voacap
- highlight "now" in VOACAP DE-DX
- compile opts to set dx cluster
- exponential backoff for voacap maps

## v4.23.0
- fix 1-sat crash in Show planner
- better diag file posting
- show backend host/IP in status
- prevent OTA crash on long pre/suffix
- fix gpio pin for alarm
- add -T for HTTP timeout
- add T= env var for HTTP timeout
- add -S for alt software server
- add _S= env var for software server
- add _B= env var for backend server

## Earlier Releases
For releases prior to v4.23.0, see [github.com/openhamclock/hamclock-client-archive/blob/main/CHANGELOG](https://github.com/openhamclock/hamclock-client-archive/blob/main/CHANGELOG).
