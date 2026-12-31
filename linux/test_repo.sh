#!/usr/bin/env bash
#
# In a throwaway Debian, Ubuntu, Fedora or RHEL-like container, as root: serve a folder made by
# "make_repo.sh <folder> http://localhost:8000", install hamclock from its stable channel as README.md
# says, and run it.
#
#   linux/test_repo.sh <folder>

set -euxo pipefail
here=$(cd "$(dirname "$0")" && pwd)
site=$(cd "$1" && pwd)
url=http://localhost:8000

if command -v apt-get >/dev/null; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    apt-get install -y curl python3 xvfb xauth
else
    dnf install -y python3 xorg-x11-xauth util-linux
    dnf install -y xorg-x11-server-Xvfb || true         # not in RHEL 10
fi
python3 -m http.server --directory "$site" 8000 >/dev/null 2>&1 &
trap 'kill %1' EXIT
sleep 2

if command -v apt-get >/dev/null; then
    mkdir -p /etc/apt/keyrings
    curl -fsSLo /etc/apt/keyrings/hamclock.asc $url/hamclock.asc
    echo "deb [signed-by=/etc/apt/keyrings/hamclock.asc] $url/stable ./" > /etc/apt/sources.list.d/hamclock.list
    apt-get update
    apt-get install -y hamclock
    version=$(dpkg-query -W -f '${Version}' hamclock)
    remove="apt-get remove -y"
else
    curl -fsSLo /etc/yum.repos.d/hamclock.repo $url/hamclock-stable.repo
    dnf install -y hamclock
    version=$(rpm -q --qf '%{VERSION}' hamclock)
    remove="dnf remove -y"
fi

# 4.35~b07.0 calls itself 4.35b07
version=${version%.*}
useradd -m tester
screen=()
if command -v xvfb-run >/dev/null; then
    screen=(xvfb-run -a -s '-screen 0 3200x1920x24')
fi
runuser -u tester -- "${screen[@]}" \
    python3 "$here"/test_package.py "${version/\~/}"
$remove hamclock
[ ! -e /usr/bin/hamclock ]
