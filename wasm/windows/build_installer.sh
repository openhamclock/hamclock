#!/usr/bin/env bash
#
# Build the Windows installer from wasm/dist/ (run wasm/build_all.sh first):
#
#   wasm/windows/build_installer.sh             # makes wasm/build/HamClock-Setup-<version>.exe
#   wasm/windows/build_installer.sh v4.35.0     # name this version instead of version.cpp's
#
# Needs makensis (sudo apt install nsis, or brew install makensis) and curl.

set -euo pipefail

# From https://www.python.org/downloads/windows/ : change both together, and PY_TAG in installer.nsi
# if the minor version changes.
PYTHON_VERSION=3.14.11
PYTHON_SHA256=6151191bc5710e215e92edd214056313415330105e563c8028b78054539dabae

HERE="$(cd "$(dirname "$0")" && pwd)"
WASM="$(dirname "$HERE")"
DIST="$WASM/dist"
BUILD="$WASM/build"
PYTHON_SETUP="$BUILD/python-$PYTHON_VERSION-amd64.exe"

command -v makensis >/dev/null || { echo "makensis not found: sudo apt install nsis" >&2; exit 1; }
if [ ! -f "$DIST/launcher.py" ] || ! ls "$DIST"/*/hamclock.wasm >/dev/null 2>&1; then
    echo "$DIST has no build: run wasm/build_all.sh first" >&2
    exit 1
fi

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }

mkdir -p "$BUILD"
if [ ! -f "$PYTHON_SETUP" ]; then
    curl -fL -o "$PYTHON_SETUP.part" "https://www.python.org/ftp/python/$PYTHON_VERSION/python-$PYTHON_VERSION-amd64.exe"
    mv "$PYTHON_SETUP.part" "$PYTHON_SETUP"
fi
if [ "$(sha256 "$PYTHON_SETUP")" != "$PYTHON_SHA256" ]; then
    echo "$PYTHON_SETUP has the wrong SHA-256: delete it and try again" >&2
    exit 1
fi

VERSION="${1:-$(sed -n 's/.*hc_version = "\([^"]*\)".*/\1/p' "$WASM/../ESPHamClock/version.cpp")}"
[ -n "$VERSION" ] || { echo "no hc_version in ESPHamClock/version.cpp" >&2; exit 1; }
OUTFILE="$BUILD/HamClock-Setup-$VERSION.exe"

cd "$HERE"
makensis -V2 -WX -DVERSION="$VERSION" -DDIST="$DIST" -DPYTHON_SETUP="$PYTHON_SETUP" -DOUTFILE="$OUTFILE" installer.nsi
echo "Built $OUTFILE"
