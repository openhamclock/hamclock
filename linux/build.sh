#!/usr/bin/env bash
#
# Build linux/dist/hamclock-<tag>-<arch>.deb and .rpm for this computer's processor: HamClock at every
# size, for X11 and as a web server.
#
#   linux/build.sh                  # version from ESPHamClock/version.cpp
#   TAG=v4.35b07.0 linux/build.sh   # version from a release tag
#
# Programs need at least the libraries they were built with, so build on an old system: Ubuntu 22.04, as
# .github/workflows/linux.yml does. With old_glibc.h that also covers RHEL 9. It needs
#
#   apt install build-essential libx11-dev libgpiod-dev rpm

set -euo pipefail
cd "$(dirname "$0")"                            # linux/

TAG=${TAG:-v$(sed -n 's/.*hc_version = "\([^"]*\)".*/\1/p' ../ESPHamClock/version.cpp).0}
if ! [[ "$TAG" =~ ^[vV]([0-9]+\.[0-9]+)(b[0-9][0-9])?\.([0-9]+)$ ]]; then
    echo "tag '$TAG' must look like v4.35.0 or v4.35b00.0" >&2
    exit 1
fi
hc_version=${BASH_REMATCH[1]}${BASH_REMATCH[2]}
# ~ sorts before anything else, so 4.35~b07.0 is older than 4.35.0
version=${BASH_REMATCH[1]}${BASH_REMATCH[2]:+"~${BASH_REMATCH[2]}"}.${BASH_REMATCH[3]}
arch=$(dpkg --print-architecture)
maintainer="Open HamClock <openhamclock@users.noreply.github.com>"
summary="Clock and map with live information for amateur radio operators"

rm -rf build dist
mkdir -p build/gpiod dist
ROOT=$PWD/build/root
install -d "$ROOT"/usr/bin

# only the static libgpiod here, so the linker takes it: its shared library differs between distributions
ln -s "$(dpkg -L libgpiod-dev | grep '/libgpiod\.a$')" build/gpiod/

cp -R ../ESPHamClock build/
src=build/ESPHamClock
sed -i 's/\(hc_version = "\)[^"]*/\1'"$hc_version/" $src/version.cpp
for target in hamclock hamclock-web; do
    for size in 800x480 1600x960 2400x1440 3200x1920; do
        echo "== $target-$size"
        make -C $src clean >/dev/null
        # the package manager does the updates, hence NO_UPGRADE
        make -C $src -j"$(nproc)" $target-$size B=ohb.hamclock.app:80 CPPFLAGS="-MMD -MP -DNO_UPGRADE -include $PWD/old_glibc.h" \
            LDXXFLAGS="-L../gpiod -LArduinoLib -LwsServer -Lzlib-hc -pthread -s"
        install $src/$target-$size "$ROOT"/usr/bin/
    done
done
if objdump -T "$ROOT"/usr/bin/* | grep -E 'GLIBC_2\.(3[5-9]|[4-9][0-9])'; then
    echo "these are not in RHEL 9: see old_glibc.h" >&2
    exit 1
fi
ln -s hamclock-800x480 "$ROOT"/usr/bin/hamclock         # as in the Makefile; fits every screen

install -Dm644 hamclock.desktop -t "$ROOT"/usr/share/applications
install -Dm644 $src/hamclock.png -t "$ROOT"/usr/share/pixmaps
install -Dm644 $src/hamclock.1 -t "$ROOT"/usr/share/man/man1
gzip -9n "$ROOT"/usr/share/man/man1/hamclock.1
install -Dm644 ../LICENSE "$ROOT"/usr/share/doc/hamclock/copyright
install -d "$ROOT"/usr/share/doc/hamclock/licenses
install -m644 ../licenses/* "$ROOT"/usr/share/doc/hamclock/licenses/
cat >> "$ROOT"/usr/share/doc/hamclock/copyright <<END

The programs include libgpiod, under the GNU LGPL 2.1 or later: https://libgpiod.readthedocs.io
The source of HamClock, to link it with another libgpiod: https://github.com/openhamclock/hamclock
END

echo "== .deb"
mkdir -p build/debian "$ROOT"/DEBIAN
touch build/debian/control                      # dpkg-shlibdeps wants one
depends=$(cd build && dpkg-shlibdeps -O root/usr/bin/hamclock-*x* | sed -n 's/^shlibs:Depends=//p')
[ -n "$depends" ]
cat > "$ROOT"/DEBIAN/control <<END
Package: hamclock
Version: $version
Architecture: $arch
Maintainer: $maintainer
Installed-Size: $(du -sk "$ROOT"/usr | cut -f1)
Depends: $depends, curl
Recommends: xdg-utils
Section: hamradio
Priority: optional
Homepage: https://github.com/openhamclock/hamclock
Description: $summary
 HamClock shows time, weather, space weather, satellites, propagation and spots
 around a world map. hamclock-<size> shows it in a window and
 hamclock-web-<size> serves it to web browsers.
END
dpkg-deb --root-owner-group -Zxz --build "$ROOT" dist/hamclock-"$TAG"-"$arch".deb
rm -r "$ROOT"/DEBIAN

echo "== .rpm"
cat > build/hamclock.spec <<END
Name: hamclock
Version: $version
Release: 1
Summary: $summary
License: MIT AND LGPL-2.1-or-later AND GPL-2.0-or-later AND GPL-3.0-or-later AND BSD-3-Clause AND BSD-2-Clause AND Apache-2.0 AND OFL-1.1 AND Zlib AND CC-BY-SA-3.0
URL: https://github.com/openhamclock/hamclock
Requires: curl
Recommends: xdg-utils
%description
HamClock shows time, weather, space weather, satellites, propagation and spots
around a world map. hamclock-<size> shows it in a window and
hamclock-web-<size> serves it to web browsers.
%install
cp -a $ROOT/. %{buildroot}
%files
/usr/bin/*
/usr/share/applications/*
/usr/share/pixmaps/*
/usr/share/man/man1/*
%doc /usr/share/doc/hamclock
END
# the programs are stripped already, and Ubuntu's rpm would name the wrong places for Fedora's
rpmbuild -bb --define "_topdir $PWD/build/rpm" --define "_rpmdir $PWD/build/rpm" \
    --define "__os_install_post %{nil}" --define "debug_package %{nil}" --define "_build_id_links none" --define "_binary_payload w7.xzdio" \
    build/hamclock.spec
mv build/rpm/*/*.rpm dist/hamclock-"$TAG"-"$arch".rpm
ls -l dist
