# HamClock Client

[![C++11 web](https://img.shields.io/github/actions/workflow/status/openhamclock/hamclock/compile-web.yml?branch=main&label=C%2B%2B11%20web&logo=cplusplus&style=flat)](https://github.com/openhamclock/hamclock/actions/workflows/compile-web.yml) [![C++11 Pi](https://img.shields.io/github/actions/workflow/status/openhamclock/hamclock/compile-fb0.yml?branch=main&label=C%2B%2B11%20Pi&logo=raspberrypi&style=flat)](https://github.com/openhamclock/hamclock/actions/workflows/compile-fb0.yml) [![Wasm](https://img.shields.io/github/actions/workflow/status/openhamclock/hamclock/wasm.yml?branch=main&label=Wasm&logo=webassembly&style=flat)](https://github.com/openhamclock/hamclock/actions/workflows/wasm.yml) [![Android](https://img.shields.io/github/actions/workflow/status/openhamclock/hamclock/android.yml?branch=main&label=Android&logo=android&style=flat)](https://github.com/openhamclock/hamclock/actions/workflows/android.yml) [![Vega](https://img.shields.io/github/actions/workflow/status/openhamclock/hamclock/vega.yml?label=Vega&logo=amazon&style=flat)](https://github.com/openhamclock/hamclock/actions/workflows/vega.yml) [![Windows](https://img.shields.io/github/actions/workflow/status/openhamclock/hamclock/windows.yml?branch=main&label=Windows&logo=windows&style=flat)](https://github.com/openhamclock/hamclock/actions/workflows/windows.yml) [![Pebble](https://img.shields.io/github/actions/workflow/status/openhamclock/hamclock/pebble.yml?branch=main&label=Pebble&style=flat)](https://github.com/openhamclock/hamclock/actions/workflows/pebble.yml)

This repository is the primary source for ongoing maintenance of the HamClock Client,
aka the HamClock "frontend", and often just referred to as "HamClock".

It is intended as a reference implementation for use with backend servers
that are compatible with the original Clear Sky Institute service and the evolving backend standards
being developed by the [Open Hamclock Standards](https://github.com/openhamclock/hamclock-standards) project.

See [doc](./doc/) for all the information and documentation related to installing, using, and developing HamClock.

The HamClock Client was originally created by Clear Sky Institute, and made available under an [MIT License](./LICENSE).
This repository was started with the source code for Clear Sky Institute's HamClock v4.22, the final version they created.

An archive of historical HamClock Client releases up to 4.22 is available at <https://github.com/openhamclock/hamclock-client-archive>.

## Contributing

Bug reports and pull requests are welcome on GitHub at
<https://github.com/openhamclock/hamclock/issues>

## Releases & Docker Builds

For instructions on building local images, setting up SSH signing keys, and triggering releases via GitHub Actions, see [RELEASE.md](RELEASE.md).

## Code signing policy

Free code signing provided by [SignPath.io](https://signpath.io), certificate by [SignPath Foundation](https://signpath.org).

We are applying for this for HamClock for Windows. Until it is approved, the Windows installer is not signed.

* Committers and reviewers: [komacke](https://github.com/komacke), [wasatch-dev](https://github.com/wasatch-dev)
* Approvers: [komacke](https://github.com/komacke), [wasatch-dev](https://github.com/wasatch-dev)
* Privacy policy: [HamClock for Windows](privacy-policy.md#windows-app), including the other services it can contact

## Related

* [HamClock Standards](https://github.com/openhamclock/hamclock-standards) - specifications source
* [HamClock Client](https://github.com/openhamclock/hamclock) - reference frontend implementation source
    * available on [Google Play](https://play.google.com/store/apps/details?id=org.openhamclock.hamclock) and the Amazon Appstore (see [Android documentation](./android/README.md))
    * [Windows](./windows/README.md) - installer for 64-bit Windows 10 and 11
    * [iOS & Apple Watch](./ios/README.md) - iPhone, iPad, and Apple Watch app (TestFlight)
    * [Pebble](./pebble/README.md) - watch app for the Core Devices Pebble 2 Duo, Time 2 and Round 2, and the Pebble Time, Time Round and Pebble 2 (`.pbw` attached to each release)
    * runs in a web browser, built with WebAssembly (see [WebAssembly documentation](./wasm/README.md))
    * [Linux packages](./linux/README.md) - `.deb` and `.rpm` for Debian, Ubuntu, 64-bit Raspberry Pi OS, RHEL 9 and 10 and Fedora
    * [Raspberry Pi OS & Debian](./debian/) - pre-built flashable disk images, automated script, and build instructions
    * [Docker](./docker/README.md) - containerized deployment
    * [User Contributions & Community Guides](./hamclock-contrib/README.md) - Windows (WSL2/WSLg), Proxmox LXC, web proxy, and custom scripts
    * [HamClockLauncher](https://github.com/huberthickman/HamClockLauncher) - macOS frontend installer/launcher source
    * also many appliances available for sale, with HamClock pre-installed and automatically maintained
* [HamClock Pi Images](https://github.com/openhamclock/hamclock-pi-image) - ready-to-flash Raspberry Pi images (Desktop, Web, and Framebuffer)
* [HamClock for Roku](https://github.com/openhamclock/roku-viewer-for-hamclock) ([Channel Store](https://my.roku.com/account/add/9NPZQZD)) - thin-client Roku channel viewer for streaming an existing web instance on the local network
* Open Hamclock Backend project
    * <https://ohb.works/> - main site
    * <https://github.com/openhamclock/open-hamclock-backend> - source
* [hamclock.com](https://hamclock.com) backend
