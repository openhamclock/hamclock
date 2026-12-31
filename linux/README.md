# HamClock packages for Linux

A `.deb` for Debian 12, Ubuntu 22.04, 64-bit Raspberry Pi OS 12 and later, and an `.rpm` for RHEL 9 and 10
(with Rocky, AlmaLinux and other clones) and Fedora, both for 64-bit PCs (amd64) and 64-bit ARM (arm64).

## Install

The repositories give you updates along with the rest of your system. For betas, write `beta` instead of `stable`.

Debian, Ubuntu, Raspberry Pi OS:

```bash
sudo mkdir -p /etc/apt/keyrings
sudo curl -fsSLo /etc/apt/keyrings/hamclock.asc https://openhamclock.github.io/hamclock/hamclock.asc
echo "deb [signed-by=/etc/apt/keyrings/hamclock.asc] https://openhamclock.github.io/hamclock/stable ./" | sudo tee /etc/apt/sources.list.d/hamclock.list
sudo apt update
sudo apt install hamclock
```

RHEL, its clones, Fedora:

```bash
sudo curl -fsSLo /etc/yum.repos.d/hamclock.repo https://openhamclock.github.io/hamclock/hamclock-stable.repo
sudo dnf install hamclock
```

Or download a file from the [releases](https://github.com/openhamclock/hamclock/releases) and install just that, with
`sudo apt install ./hamclock-*.deb` or `sudo dnf install ./hamclock-*.rpm`.

## Run

Start HamClock from the menu; right-click its icon for the larger sizes. Or in a terminal:

- `hamclock-800x480`, `hamclock-1600x960`, `hamclock-2400x1440`, `hamclock-3200x1920`: in a window. `hamclock` is
  the first of these.
- `hamclock-web-800x480` and so on: no window; open `http://<address>:8081/live.html` in a browser.

`man hamclock` lists the options. The backend is `ohb.hamclock.app:80` unless you give another with `-b`.

What is different from HamClock built with `install-hc-rpi` or `make install`:

- apt or dnf updates it, so it doesn't offer to update itself.
- It doesn't run as root. Rebooting or shutting down the computer from its menu, and GPIO, work only if your user may
  do that. On Raspberry Pi OS, GPIO needs the `gpio` group.
- It uses the same settings, in `~/.hamclock`. Remove the old `/usr/local/bin/hamclock`, or typing `hamclock` still
  starts that one.
- Nothing starts it at boot. There are no framebuffer (fb0) programs and no 32-bit packages: build those from
  source, see [Raspberry Pi OS & Debian](../debian/README.md).

## Files

- `build.sh`: builds both packages for this computer's processor in `dist/`.
- `old_glibc.h`: lets programs built on Ubuntu 22.04 run on RHEL 9.
- `hamclock.desktop`: the menu entry.
- `make_repo.sh`: makes the signed repositories from packages. [RELEASE.md](../RELEASE.md#linux-package-repositories)
  has the setup.
- `test_repo.sh`, `test_package.py`: install from such repositories and run HamClock at every size.
- `build/`, `dist/`: build output, ignored by git.
