#!/bin/sh
set -eu

if [ "$(id -u)" -ne 0 ]; then
    echo "Run this installer as root." >&2
    exit 1
fi

project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir=${1:-"$project_dir/build"}

if [ ! -x "$build_dir/raspi0-remote" ]; then
    echo "Build first: cmake -S '$project_dir' -B '$build_dir' -DCMAKE_BUILD_TYPE=Release" >&2
    echo "Then: cmake --build '$build_dir' -j" >&2
    exit 1
fi

if ! command -v pkg-config >/dev/null 2>&1 || ! pkg-config --exists json-c; then
    echo "The json-c runtime library is required (Raspberry Pi OS package: libjson-c5)." >&2
    exit 1
fi

cmake --install "$build_dir" --prefix /usr
install -d -m 0755 /var/lib/raspi0-remote
if [ ! -e /var/lib/raspi0-remote/spells.json ]; then
    install -m 0644 /usr/share/raspi0-remote/defaults/spells.json /var/lib/raspi0-remote/spells.json
fi
if [ ! -e /var/lib/raspi0-remote/harp_sequence.json ]; then
    install -m 0644 /usr/share/raspi0-remote/defaults/harp_sequence.json /var/lib/raspi0-remote/harp_sequence.json
fi

systemctl daemon-reload
systemctl enable --now raspi0-remote.service
