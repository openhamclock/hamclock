#!/usr/bin/env bash
#
# Build the browser (WebAssembly) version of HamClock at every size, strip the debug info, and put
# launcher.py beside them, so wasm/build/ can be run with the launcher or copied elsewhere as it is.
#
#   wasm/build_all.sh                    # all four sizes
#   wasm/build_all.sh 800x480 1600x960   # just these
#   wasm/build_all.sh --no-strip         # keep debug info
#
# Needs Emscripten in this shell (source <emsdk>/emsdk_env.sh), and cmake. Each size has its own
# build folder, wasm/build/<size>/, so building again only recompiles what changed.
# Written for the bash 3.2 that macOS ships.

set -euo pipefail

ALL_SIZES="800x480 1600x960 2400x1440 3200x1920"
HERE="$(cd "$(dirname "$0")" && pwd)"          # wasm/
OUT="$HERE/build"

strip=1
sizes=""
for arg in "$@"; do
    case "$arg" in
        --no-strip) strip=0 ;;
        -h|--help)  sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        800x480|1600x960|2400x1440|3200x1920) sizes="$sizes $arg" ;;
        *) echo "unknown size or option: $arg (sizes: $ALL_SIZES; --no-strip)" >&2; exit 2 ;;
    esac
done
[ -n "$sizes" ] || sizes="$ALL_SIZES"

# check the tools now rather than after minutes of compiling
for tool in emcmake em-config cmake; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "$tool not found. This needs Emscripten and cmake: run" >&2
        echo "  source ~/emsdk/emsdk_env.sh" >&2
        echo "(with the path to your emsdk) and make sure cmake is installed." >&2
        exit 1
    fi
done
if [ "$strip" = 1 ]; then
    WASM_OPT="$(em-config BINARYEN_ROOT)/bin/wasm-opt"
    if [ ! -x "$WASM_OPT" ]; then
        echo "wasm-opt not found at $WASM_OPT (it comes with emsdk); use --no-strip to skip stripping" >&2
        exit 1
    fi
fi

JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"

for size in $sizes; do
    echo "=== $size"
    emcmake cmake -S "$HERE" -B "$OUT/$size" -DHC_SIZE="$size" >/dev/null
    cmake --build "$OUT/$size" -j"$JOBS"
    # strip only after a fresh link: stripping again would re-optimize an already stripped file
    stamp="$OUT/$size/.stripped"
    if [ "$strip" = 1 ] && { [ ! -f "$stamp" ] || [ "$OUT/$size/hamclock.wasm" -nt "$stamp" ]; }; then
        "$WASM_OPT" --enable-threads --enable-bulk-memory --enable-mutable-globals \
            --enable-sign-ext --strip-debug -O2 \
            "$OUT/$size/hamclock.wasm" -o "$OUT/$size/hamclock.wasm"
        touch "$stamp"
    fi
done

cp "$HERE/launcher.py" "$OUT/"

echo
echo "Built in $OUT:"
for size in $sizes; do
    printf '  %-10s %s bytes\n' "$size" "$(wc -c < "$OUT/$size/hamclock.wasm" | tr -d ' ')"
done
echo "Run: python3 $OUT/launcher.py    (Windows: py, with backslashes)"
