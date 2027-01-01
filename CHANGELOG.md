# HamClock Release Notes

## Unreleased
- add native Windows app (MSI installer & Microsoft Store MSIX; COM-port GPS, WSJT-X, tray menu for logs/ADIF/POTA/antennas)
- add Linux packages (`.deb` and `.rpm`, amd64 and arm64) and signed apt and dnf repositories
- add iOS/iPadOS app with Apple Watch companion (satellite passes, space weather & complication, HF bands, On The Air, Live Spots)
- add Pebble watch app (6 screens, reorderable cards, pass cycling) and PebbleOS complication plugin (Space Weather, Next Pass)
- add WebAssembly browser build (`wasm/`) with launcher, user guide PDF, REST API, local relay (`rigctld`, `rotctld`, `flrig`, `gpsd`), UDP spots, and VOACAP maps
- disable automatic fatal-error diagnostics upload (`NO_POST_DIAGS`)
- scrub diagnostic log more thoroughly
- updated HamClock app icon across platforms
- allow one-finger pan when zoomed across live web, Android, iOS, Windows, and Wasm
- add user-selectable display resolutions (`1600x960`, `2400x1440`, `3200x1920`) for Android, Vega, and iOS
- default Docker and Wasm builds to Computer NTP (keeping Built-in NTP selections across restarts)
- add Live Spots watch mode for any callsign other than DE (keeps Grid mode, updates without re-fetching)
- smooth satellite footprint updates without repainting the map and animate paths with marching dashes
- add NA Time Zones map grid, Big dialogs menus, ONTA region (continent) spot filtering, and Map badges setup option
- move map hover bar below badges; skip fetching Fires while badges are hidden and erase glyphs when turned off
- show release notes when tapping version on `NO_UPGRADE` builds
- add Android battery percentage overlay, live DE refresh via REST, and arrow pointer on Fire OS 6+; hide run-in-background option on Android 12+ (API 31+)
- update Santa tracking to follow the NORAD route with a new sleigh and reindeer image
- improve responsiveness and offline resilience:
  - download backend data on a background thread and cap map sweep to 15 ms per loop
  - bound DNS lookups, use cached files/maps while unreachable, and keep last good weather when rate limited
  - fix main loop throttle, drop explicit `-t` CPU flags on Android/Docker, and retry stale Aurora data sooner
  - draw solid spot paths with longer chords and send full live web frame when an update is too wide
- show `Yes` for `ADIF?` and `I2C file?` in Setup so a tap can turn them off; fit the city name bar to the name length
- replace GPL/CC BY-SA/GNU FDL code across platforms (WebSocket server, line drawing, color, nearest-point search, NASA Moon image) and ship `licenses/` in packages
- enable `NO_HW_IO` on non-hardware platforms; detect Linux User-Agent at runtime and pass `DEFAULT_NTP_OS=1` through OTA
- add macOS WiFi RSSI via CoreWLAN; ask for missing call sign first in Setup and improve tap tolerance and call sign digit hits
- fixes:
  - Android: inset settings button oval to prevent clipping; avoid killing process on activity recreation/config changes
  - black patch left on the map where the info box was
  - `dxpeds` zero-initialization and `freeDXPeds` / `checkActiveDXPeds` memory bugs
  - `plotfb` clipping so off-screen text cannot wrap
  - NCDXF Spc Wx menu selection and Linux WiFi dBm reading
  - `-O2` UB in `doReboot()` / `doExit()`, `wsServer` connection table double-setup, and `ws_socket`/DNS/UDP/`Time.cpp`/`crackArgs`/restart-global bugs
- remove deprecated `dashboard.html`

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
