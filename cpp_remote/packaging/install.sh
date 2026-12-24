#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJECT_DIR=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)
PACKAGE=${1:-"$PROJECT_DIR/build/packages/raspi0-remote_0.1.0_armhf.deb"}

if [ "$(id -u)" -ne 0 ]; then
    echo "Run this installer as root." >&2
    exit 1
fi

if ! dpkg-query -W -f='${Status}' raspi0-gadget-setup 2>/dev/null |
    grep -qx 'install ok installed'; then
    echo "Install raspi0-gadget-setup first and reboot the Pi, then install the web package." >&2
    exit 1
fi

if [ ! -f "$PACKAGE" ]; then
    echo "Web package not found: $PACKAGE" >&2
    echo "Build it with packaging/build-packages.sh on Raspberry Pi OS Lite 32-bit." >&2
    exit 1
fi

apt-get install -y "$PACKAGE"
