## Summary

<!-- Brief description of the change and why it's needed. -->

## Platforms & checks (especially for `ESPHamClock/` changes)

- [ ] `make -C ESPHamClock test` passes
- [ ] Linux X11 (`hamclock-*`) — build + smoke test
- [ ] Linux web (`hamclock-web-*`) / Docker (Alpine/musl) — build + live web update
- [ ] Raspberry Pi (`fb0`) — Wi-Fi / Ethernet Setup & rendering
- [ ] Windows (MSYS2) — build + smoke test
- [ ] WASM — build + smoke test
- [ ] Android — build + touch/UI check on device
- [ ] iOS — build + touch/UI check on device
- [ ] Vega — build + smoke test (if engine affected)

## Licenses / notices

- [ ] If third-party code, fonts, or assets were added, removed, or replaced, `licenses/README.md` (and `ios/HamClock/Licenses.txt` for iOS) are updated.
