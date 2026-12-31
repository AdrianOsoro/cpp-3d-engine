#!/usr/bin/env bash
# For GitHub's machines, in the image gcc:16.2.0: installs CMake, Ninja and zlib, from Debian's archive as it was on one day, so that every run gets the
# same versions. THIRD_PARTY.md names them. Not for your own computer.
set -euo pipefail
[[ ${CI:-} == true ]] || { echo "only for GitHub's machines: it replaces the list of where packages come from" >&2; exit 2; }
rm -f /etc/apt/sources.list /etc/apt/sources.list.d/*
archive=https://snapshot.debian.org/archive day=20261230T000000Z signed=signed-by=/usr/share/keyrings/debian-archive-keyring.gpg
cat > /etc/apt/sources.list.d/pinned.list <<END
deb [check-valid-until=no $signed] $archive/debian/$day trixie main
deb [check-valid-until=no $signed] $archive/debian/$day trixie-updates main
deb [check-valid-until=no $signed] $archive/debian-security/$day trixie-security main
END
apt-get -o Acquire::Retries=5 update -qq
apt-get -o Acquire::Retries=5 install -y -qq --no-install-recommends cmake=3.31.6-2 ninja-build=1.12.1-1 'zlib1g-dev=1:1.3.dfsg+really1.3.1-1+deb13u1'
