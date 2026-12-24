#!/bin/sh
set -eu

PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
VERSION=${VERSION:-0.1.0}
GADGET_VERSION=${GADGET_VERSION:-1.0.0}
ARCH=$(dpkg --print-architecture)
BUILD_DIR=${BUILD_DIR:-"$PROJECT_DIR/build"}
OUTPUT_DIR=${OUTPUT_DIR:-"$BUILD_DIR/packages"}

if [ "$ARCH" != armhf ]; then
    echo "These packages target Raspberry Pi OS Lite (32-bit), architecture armhf; current architecture is $ARCH." >&2
    echo "Build on the Pi Zero W or configure an armhf cross-toolchain first." >&2
    exit 1
fi

case "$VERSION" in
    ""|*[!0-9A-Za-z.+:~_-]*)
        echo "Invalid Debian package version: $VERSION" >&2
        exit 1
        ;;
esac
case "$GADGET_VERSION" in
    ""|*[!0-9A-Za-z.+:~_-]*)
        echo "Invalid gadget package version: $GADGET_VERSION" >&2
        exit 1
        ;;
esac

cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build "$BUILD_DIR" -j
ctest --test-dir "$BUILD_DIR" --output-on-failure
rm -rf "$BUILD_DIR/install-root"
DESTDIR="$BUILD_DIR/install-root" cmake --install "$BUILD_DIR" --prefix /usr

mkdir -p "$OUTPUT_DIR"
for package in raspi0-gadget-setup raspi0-remote; do
    root="$BUILD_DIR/package-root/$package"
    rm -rf "$root"
    mkdir -p "$root/DEBIAN"
    package_version=$VERSION
    if [ "$package" = raspi0-gadget-setup ]; then
        package_version=$GADGET_VERSION
    fi
    sed -e "s/@VERSION@/$package_version/g" \
        -e "s/@GADGET_VERSION@/$GADGET_VERSION/g" \
        "$PROJECT_DIR/packaging/deb/$package.control" > "$root/DEBIAN/control"
    for script in postinst prerm postrm; do
        if [ -f "$PROJECT_DIR/packaging/deb/$package.$script" ]; then
            install -m 0755 "$PROJECT_DIR/packaging/deb/$package.$script" "$root/DEBIAN/$script"
        fi
    done
done

gadget="$BUILD_DIR/package-root/raspi0-gadget-setup"
install -d "$gadget/usr/lib/raspi0-gadget-setup/network" \
    "$gadget/etc/raspi0-remote" \
    "$gadget/etc/NetworkManager/conf.d" \
    "$gadget/etc/udev/rules.d" \
    "$gadget/lib/systemd/system"
install -m 0755 "$PROJECT_DIR/packaging/gadget/raspi0-gadget-setup" \
    "$gadget/usr/lib/raspi0-gadget-setup/raspi0-gadget-setup"
install -m 0755 "$PROJECT_DIR/packaging/gadget/setup-usb-gadget" \
    "$gadget/usr/lib/raspi0-gadget-setup/setup-usb-gadget"
install -m 0755 "$PROJECT_DIR/packaging/gadget/stop-usb-gadget" \
    "$gadget/usr/lib/raspi0-gadget-setup/stop-usb-gadget"
install -m 0755 "$PROJECT_DIR/packaging/gadget/usb-ics-watch" \
    "$gadget/usr/lib/raspi0-gadget-setup/usb-ics-watch"
install -m 0644 "$PROJECT_DIR/packaging/gadget/90-raspi0-remote-gadget.conf" \
    "$gadget/usr/lib/raspi0-gadget-setup/90-raspi0-remote-gadget.conf"
install -m 0644 "$PROJECT_DIR/packaging/gadget/network/"*.nmconnection \
    "$gadget/usr/lib/raspi0-gadget-setup/network/"
install -m 0600 "$PROJECT_DIR/packaging/gadget/access-point.conf" \
    "$gadget/etc/raspi0-remote/access-point.conf"
install -m 0644 "$PROJECT_DIR/packaging/gadget/90-raspi0-remote-gadget.conf" \
    "$gadget/etc/NetworkManager/conf.d/90-raspi0-remote-gadget.conf"
install -m 0644 "$PROJECT_DIR/packaging/gadget/99-raspi0-remote-hid.rules" \
    "$gadget/etc/udev/rules.d/99-raspi0-remote-hid.rules"
install -m 0644 "$PROJECT_DIR/packaging/gadget/raspi0-usb-gadget.service" \
    "$gadget/lib/systemd/system/raspi0-usb-gadget.service"
install -m 0644 "$PROJECT_DIR/packaging/gadget/raspi0-usb-ics.service" \
    "$gadget/lib/systemd/system/raspi0-usb-ics.service"
printf '%s\n' /etc/raspi0-remote/access-point.conf \
    /etc/NetworkManager/conf.d/90-raspi0-remote-gadget.conf \
    /etc/udev/rules.d/99-raspi0-remote-hid.rules \
    > "$gadget/DEBIAN/conffiles"

app="$BUILD_DIR/package-root/raspi0-remote"
install -d "$app/usr/bin" "$app/usr/share/raspi0-remote" "$app/lib/systemd/system"
install -m 0755 "$BUILD_DIR/raspi0-remote" "$app/usr/bin/raspi0-remote"
cp -a "$BUILD_DIR/install-root/usr/share/raspi0-remote/web" "$app/usr/share/raspi0-remote/"
cp -a "$BUILD_DIR/install-root/usr/share/raspi0-remote/defaults" "$app/usr/share/raspi0-remote/"
install -m 0644 "$PROJECT_DIR/packaging/raspi0-remote.service" \
    "$app/lib/systemd/system/raspi0-remote.service"

dpkg-deb --build --root-owner-group "$gadget" \
    "$OUTPUT_DIR/raspi0-gadget-setup_${GADGET_VERSION}_armhf.deb"
dpkg-deb --build --root-owner-group "$app" \
    "$OUTPUT_DIR/raspi0-remote_${VERSION}_armhf.deb"
echo "Packages created under $OUTPUT_DIR"
