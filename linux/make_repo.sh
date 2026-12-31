#!/usr/bin/env bash
#
# Turn a folder of packages into signed apt and dnf repositories, to be served at <url>:
#
#   linux/make_repo.sh <folder> <url>
#
# <folder>/stable/ and <folder>/beta/ hold the .deb and .rpm files; either may be empty. GPG_KEY is the
# private key, ASCII armored, without a passphrase. It needs
#
#   apt install apt-utils createrepo-c gnupg rpm

set -euo pipefail
: "${GPG_KEY:?must be the private key to sign with}"
cd "$1"
url=${2%/}

GNUPGHOME=$(mktemp -d)
export GNUPGHOME
trap 'gpgconf --kill gpg-agent; rm -rf "$GNUPGHOME"' EXIT
gpg --batch --quiet --import <<< "$GPG_KEY"
key=$(gpg --batch --list-secret-keys --with-colons | awk -F: '/^fpr/ {print $10; exit}')
sign() { gpg --batch --yes --local-user "$key" --armor "$@"; }
gpg --armor --export "$key" > hamclock.asc

for channel in stable beta; do
    mkdir -p $channel
    (
        cd $channel
        shopt -s nullglob
        for rpm in *.rpm; do
            # Debian and Ubuntu have no gpg2, which rpmsign looks for
            rpmsign --define "__gpg $(command -v gpg)" --define "_gpg_name $key" --addsign "$rpm"
        done
        createrepo_c --quiet .
        sign --detach-sign repodata/repomd.xml              # repomd.xml.asc

        apt-ftparchive packages . > Packages
        gzip -9nk Packages
        apt-ftparchive -o APT::FTPArchive::Release::Origin=HamClock \
            -o APT::FTPArchive::Release::Label=HamClock \
            -o APT::FTPArchive::Release::Suite=$channel \
            -o APT::FTPArchive::Release::Architectures="amd64 arm64" release . > "$GNUPGHOME"/Release
        mv "$GNUPGHOME"/Release .
        sign --clearsign --output InRelease Release
        sign --detach-sign --output Release.gpg Release
    )
    cat > hamclock-$channel.repo <<END
[hamclock]
name=HamClock ($channel)
baseurl=$url/$channel
gpgkey=$url/hamclock.asc
gpgcheck=1
repo_gpgcheck=1
END
    # the same for apt, with the key in it: indented, and a dot for its blank line
    cat > hamclock-$channel.sources <<END
Types: deb
URIs: $url/$channel
Suites: ./
Signed-By:
$(sed 's/^$/./; s/^/ /' hamclock.asc)
END
done
