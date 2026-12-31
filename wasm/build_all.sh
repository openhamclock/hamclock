#!/usr/bin/env bash
#
# Build the browser (WebAssembly) version of HamClock at every size and assemble wasm/dist/, a
# clean folder with only what runs: launcher.py, and for each size hamclock.js, a stripped
# hamclock.wasm, index.html, devserver.py and the tab icon (hamclock.ico, hamclock.png). The same
# layout as the release zip, so wasm/dist/ can be run with its launcher, zipped, or copied
# to another computer as it is.
#
#   wasm/build_all.sh                    # all four sizes
#   wasm/build_all.sh 800x480 1600x960   # just these (other sizes already in wasm/dist/ stay)
#   wasm/build_all.sh --no-strip         # keep debug info in wasm/dist/
#   wasm/build_all.sh --clean            # remove wasm/build/, wasm/dist/, wasm/__pycache__/
#
# Needs Emscripten 6.0.3 in this shell (source <emsdk>/emsdk_env.sh), and cmake. CMake builds each size
# in its own folder, wasm/build/<size>/, so building again only recompiles what changed; those
# folders also hold CMake's own files and objects, which is why wasm/dist/ exists.
# Written for the bash 3.2 that macOS ships.

set -euo pipefail

EMSCRIPTEN_VERSION=6.0.3                       # also in .github/workflows/wasm.yml and release.yml
ALL_SIZES="800x480 1600x960 2400x1440 3200x1920"
HERE="$(cd "$(dirname "$0")" && pwd)"          # wasm/
BUILD="$HERE/build"
DIST="$HERE/dist"

strip=1
sizes=""
for arg in "$@"; do
    case "$arg" in
        --no-strip) strip=0 ;;
        --clean)    rm -rf "$BUILD" "$DIST" "$HERE/__pycache__"; exit 0 ;;
        -h|--help)  sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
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
if [ "$(emcc -dumpversion)" != "$EMSCRIPTEN_VERSION" ]; then
    echo "This needs Emscripten $EMSCRIPTEN_VERSION, but emcc is $(emcc -dumpversion). In your emsdk folder, run" >&2
    echo "  git pull && ./emsdk install $EMSCRIPTEN_VERSION && ./emsdk activate $EMSCRIPTEN_VERSION" >&2
    echo "then source emsdk_env.sh again." >&2
    exit 1
fi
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
    emcmake cmake -S "$HERE" -B "$BUILD/$size" -DHC_SIZE="$size" >/dev/null
    cmake --build "$BUILD/$size" -j"$JOBS"

    # copy only what runs, as the release workflow does; the build folder is left as CMake made it
    rm -rf "$DIST/$size"
    mkdir -p "$DIST/$size"
    cp "$BUILD/$size/hamclock.js" "$BUILD/$size/index.html" "$BUILD/$size/devserver.py" \
       "$BUILD/$size/hamclock.ico" "$BUILD/$size/hamclock.png" "$DIST/$size/"
    if [ "$strip" = 1 ]; then
        "$WASM_OPT" --enable-threads --enable-bulk-memory --enable-mutable-globals \
            --enable-sign-ext --strip-debug -O2 \
            "$BUILD/$size/hamclock.wasm" -o "$DIST/$size/hamclock.wasm"
    else
        cp "$BUILD/$size/hamclock.wasm" "$DIST/$size/"
    fi
done

cp "$HERE/launcher.py" "$DIST/"
# the user guide, if rendered (quarto render wasm/docs/user-guide.qmd); Help > User Guide opens it
if [ -f "$HERE/docs/user-guide.pdf" ]; then
    cp "$HERE/docs/user-guide.pdf" "$DIST/"
else
    rm -f "$DIST/user-guide.pdf"
fi

echo
echo "Built in $DIST:"
for size in $ALL_SIZES; do
    if [ -f "$DIST/$size/hamclock.wasm" ]; then
        printf '  %-10s %s bytes\n' "$size" "$(wc -c < "$DIST/$size/hamclock.wasm" | tr -d ' ')"
    fi
done
echo "Run: python3 $DIST/launcher.py    (Windows: py, with backslashes)"
