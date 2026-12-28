#!/usr/bin/env bash
#
# Build HamClock for Windows: the web version of HamClock at every size, HamClock.exe which starts it
# and shows its window, and an installer for all of them, windows/dist/HamClock-Setup.exe.
#
#   windows/build.sh                # everything
#   windows/build.sh 1600x960       # just this size, no installer: run windows/build/app/HamClock.exe
#   windows/build.sh --clean        # remove windows/build/ and windows/dist/
#
# Run it in the "MSYS2 MSYS" shell from https://www.msys2.org after
#
#   pacman -S --needed gcc make dash mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-nsis
#
# HamClock itself is a Unix program, so it is built with MSYS2's own gcc and needs msys-2.0.dll, which is
# packed with it. HamClock.exe is an ordinary Windows program so it is built with the UCRT64 gcc.
# Each size is built in its own copy of ESPHamClock, windows/build/<size>/, so building again only
# recompiles what changed.

set -euo pipefail

PACKAGES="gcc make dash mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-nsis"   # also in .github/workflows/windows.yml
ALL_SIZES="800x480 1600x960 2400x1440 3200x1920"
UCRT=/ucrt64/bin

cd "$(dirname "$0")"                            # windows/
SRC=../ESPHamClock
APP=build/app                                   # everything that gets installed
BIN=$APP/engine/usr/bin

sizes=""
for arg in "$@"; do
    case "$arg" in
        --clean)    rm -rf build dist; exit 0 ;;
        -h|--help)  sed -n '2,17p' build.sh | sed 's/^# \{0,1\}//'; exit 0 ;;
        800x480|1600x960|2400x1440|3200x1920) sizes="$sizes $arg" ;;
        *) echo "unknown size or option: $arg (sizes: $ALL_SIZES)" >&2; exit 2 ;;
    esac
done
[ -n "$sizes" ] || sizes="$ALL_SIZES"

# check a few things now rather than after minutes of compiling
for tool in /usr/bin/g++ /usr/bin/make /usr/bin/dash $UCRT/gcc $UCRT/windres $UCRT/makensis; do
    if [ ! -x "$tool" ]; then
        echo "$tool not found. In the MSYS2 MSYS shell, run" >&2
        echo "  pacman -S --needed $PACKAGES" >&2
        exit 1
    fi
done
if grep -q $'\r' $SRC/Makefile; then
    echo "This copy of HamClock has Windows line endings, which make and gcc can't use. Get it again with" >&2
    echo "  git clone -c core.autocrlf=input https://github.com/openhamclock/hamclock.git" >&2
    exit 1
fi
if compgen -G "$SRC/*.o" >/dev/null; then
    echo "ESPHamClock holds files from another build. First run" >&2
    echo "  make -C ESPHamClock clean" >&2
    exit 1
fi

mkdir -p dist $BIN $APP/engine/etc $APP/licenses

# Windows/Store wants four numbers ending in 0: 4.35b07 is 4.35.7.0, 4.35.0 is 4.35.100.0, 4.35.1 is 4.35.101.0
version=$(sed -n 's/.*hc_version = "\([^"]*\)".*/\1/p' $SRC/version.cpp)
beta=${version#*b}
tag=${TAG:-}
patch=${tag##*.}
[[ "$tag" == *.*.* && "$patch" =~ ^[0-9]+$ ]] || patch=0
if [ "$beta" != "$version" ]; then
    third=$((10#$beta))
else
    third=$((100 + 10#$patch))
fi
numbers=${version%b*}.$third.0
cat > build/version.h <<EOF
#define VERSION         "$version"
#define VERSION_NUMBERS ${numbers//./,}
EOF
cat > build/version.nsh <<EOF
!define VERSION         "$version"
!define VERSION_NUMBERS "$numbers"
EOF

# HamClock at each size. NO_UPGRADE because it can't update itself here, the installer does that, and
# VIRTUAL_MAC because there is no /sbin/ip to ask for a real one, and NO_SYSTEM_CONTROLS because it can't
# reboot or shut down Windows, and NO_POST_DIAGS because the log and settings hold personal data
(
    export PATH="/usr/bin:$PATH"
    gcc -O2 -Wall -Wextra -c -o build/engine_unix.o engine_unix.c
    gcc -O2 -Wall -Wextra -c -o build/engine_windows.o engine_windows.c
    windres -I build engine.rc -O coff -o build/engine_res.o
    link="-LArduinoLib -LwsServer -Lzlib-hc -pthread -s"
    link="$link ../../engine_unix.o ../../engine_windows.o ../../engine_res.o -liphlpapi -lcomdlg32"
    for size in $sizes; do
        echo "== HamClock $size"
        mkdir -p build/$size
        cp -Ru --preserve=timestamps $SRC build/$size/
        make -C build/$size/ESPHamClock -j"$(nproc)" hamclock-web-$size \
            CPPFLAGS="-MMD -MP -DNO_UPGRADE -DVIRTUAL_MAC -DNO_SYSTEM_CONTROLS -DNO_POST_DIAGS" LDXXFLAGS="$link"
        cp build/$size/ESPHamClock/hamclock-web-$size.exe $BIN/
    done
)

echo "== HamClock.exe"
(
    export PATH="$UCRT:$PATH"
    windres -I build launcher.rc -O coff -o build/launcher_res.o
    gcc -municode -mwindows -static -s -O2 -Wall -Wextra -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 \
        -o $APP/HamClock.exe launcher.c build/launcher_res.o \
        -lws2_32 -lshell32 -lole32 -luuid -lshlwapi -lcomctl32 -ladvapi32 -lgdi32
)

# what HamClock needs to run: the Unix library, and sh to run curl, which comes with Windows
cp /usr/bin/msys-2.0.dll /usr/bin/msys-gcc_s-seh-1.dll /usr/bin/msys-stdc++-6.dll $BIN/
cp /usr/bin/dash.exe $BIN/sh.exe
cat > $APP/engine/etc/fstab <<EOF
none / cygdrive binary,posix=0,noacl,user 0 0
none /tmp usertemp binary,posix=0,noacl 0 0
EOF

# notes and licenses, with Windows line endings
sed 's/\r*$/\r/' PRIVACY.txt > build/PRIVACY.txt
pkg() { pacman -Q "$1" | cut -d' ' -f2; }
for f in README.txt licenses/README.txt licenses/LGPL-3.txt licenses/msys2-runtime-LICENSE.txt; do
    sed "s/@VERSION@/$version/g; s/@RUNTIME@/$(pkg msys2-runtime)/g; s/@GCC@/$(pkg gcc-libs)/g; s/@DASH@/$(pkg dash)/g
        s/\r*\$/\r/" $f > $APP/$f
done
sed 's/\r*$/\r/' ../LICENSE > $APP/licenses/HamClock-LICENSE.txt
sed 's/\r*$/\r/' /usr/share/licenses/gcc-libs/COPYING3 > $APP/licenses/GPL-3.txt
sed 's/\r*$/\r/' /usr/share/licenses/gcc-libs/RUNTIME.LIBRARY.EXCEPTION > $APP/licenses/GCC-runtime-exception.txt
sed 's/\r*$/\r/' /usr/share/licenses/dash/COPYING > $APP/licenses/dash-LICENSE.txt

for size in $ALL_SIZES; do
    if [ ! -f $BIN/hamclock-web-$size.exe ]; then
        echo "Built windows/$APP/HamClock.exe. For the installer, build every size: windows/build.sh"
        exit 0
    fi
done
echo "== HamClock-Setup.exe"
$UCRT/makensis -V2 installer.nsi
echo "Built windows/dist/HamClock-Setup.exe, HamClock $version"
