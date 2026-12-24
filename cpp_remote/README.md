# raspi0-remote

A C++ replacement for the Flask UI in `existing_python/`, targeted at a
Raspberry Pi Zero W running Raspberry Pi OS Lite (32-bit) Trixie (`armhf`).
The UI keeps the existing game controls, sends fixed reports to `/dev/hidg0`
and `/dev/hidg2`, and stores editable spell data separately from the executable.

## Network and access

The setup package configures:

- The Pi Zero W OTG port as one composite USB configuration containing HID and
  RNDIS Ethernet. Windows 10/11 can use its in-box RNDIS driver; Linux hosts
  use the standard `rndis_host` kernel driver. RNDIS is used on both hosts so
  the HID function and network function share one USB configuration.
- A WPA2 2.4 GHz Wi-Fi access point named `PiZero-Remote` at
  `192.168.4.1/24`. The default password is `PiZeroRemote-ChangeMe`.
- NetworkManager USB profiles that first try to obtain a DHCP lease and
  gateway from host Internet Connection Sharing. If the host does not provide
  one, the Pi switches to USB shared mode at `10.12.194.1/28` and serves DHCP
  to the connected host. This allows a direct USB connection without ARP
  lookup and lets Windows or Linux host sharing provide the Pi an update route.
- NetworkManager shared mode on the AP, so clients can use the host's USB
  internet connection when it is being shared.

On a Linux host using NetworkManager, enable sharing on the host's USB Ethernet
connection (not on the Pi). Find the connection profile for the Pi's RNDIS
adapter with:

```sh
nmcli -f DEVICE,TYPE,STATE,CONNECTION device
nmcli -f NAME,TYPE,DEVICE connection show --active
```

Set that host-side profile to shared mode, replacing the placeholder with its
connection name:

```sh
sudo nmcli connection modify "<Pi USB connection>" ipv4.method shared
sudo nmcli connection up "<Pi USB connection>"
```

The host must also have working internet through another connection. Once the
Pi receives the host's DHCP lease and gateway, its USB watchdog switches from
the `10.12.194.1` fallback profile to the host-client profile. Without host
sharing, the fallback USB link remains available but does not provide the Pi
with internet access.

Open `http://192.168.4.1:8080` from a phone or computer connected to the Pi AP.
In direct USB fallback mode, open `http://10.12.194.1:8080`. When USB host
sharing is enabled, the Pi obtains its address from the host; the AP address
remains stable regardless.

**Change the public AP password before using the device around untrusted
people.** The app has no login and AP clients can invoke its predefined HID
actions. Edit `/etc/raspi0-remote/access-point.conf` (`AP_SSID` and
`AP_PASSWORD`), then run:

```sh
sudo raspi0-gadget-setup configure-ap
```

The setup command applies the changes through NetworkManager. Credentials may
contain letters, digits, dot, underscore, and hyphen; the password must be
8–63 characters. The AP profile itself is stored in
`/etc/NetworkManager/system-connections/raspi0-remote-ap.nmconnection`.

## Build and download the Debian packages

GitHub Actions builds and tests the project when changes under `cpp_remote/`
are pushed or proposed in a pull request. The package job runs in a Raspberry
Pi OS Lite Trixie 32-bit ARMv6 environment under emulation, so the executable
and its dependencies target the Pi Zero W rather than generic ARMv7 `armhf`.
To start a build manually, select **Actions → Build ARMv6 Debian packages →
Run workflow** in GitHub.

After a successful run, download the `raspi0-packages-armhf` artifact from that
workflow run. It contains:

- `raspi0-gadget-setup_<version>_armhf.deb` configures USB OTG, the AP,
  NetworkManager profiles, permissions, and boot services. Install this package
  manually first; it edits `/boot/firmware/config.txt` and requires a reboot.
- `raspi0-remote_<version>_armhf.deb` installs the C++ executable, web assets,
  defaults, and an enabled systemd service. It depends on
  `raspi0-gadget-setup` and starts automatically. Its version includes the
  GitHub Actions run number so later artifacts can upgrade an earlier install.
  The setup package is currently version `1.0.4`; bump `GADGET_VERSION` in the
  workflow when making another setup-package release. It backs up the boot
  configuration and converts an existing DWC2 host-mode overlay to peripheral
  mode during setup. On each gadget start it also ensures `/dev/hidg0` through
  `/dev/hidg2` are owned by the `raspi0-remote` group with mode `0660`.

After extracting the artifact on the Pi, install the packages in this order
(the globs assume one artifact's packages are in the current directory):

```sh
sudo apt install ./raspi0-gadget-setup_*_armhf.deb
sudo reboot
sudo apt install ./raspi0-remote_*_armhf.deb
```

Install the setup package while the existing connection is still available.
Its post-install step stages the AP profile but does not activate it until
reboot, avoiding an unexpected Wi-Fi disconnect during installation. The AP
profile autoconnects on the next boot. To install or upgrade only the web
package afterward, use `packaging/install.sh [path-to-raspi0-remote.deb]`.
User-edited spell configuration is kept in `/var/lib/raspi0-remote` across
web-package upgrades.

Run the app installer as root, for example:

```sh
sudo ./packaging/install.sh ./raspi0-remote_*_armhf.deb
```

The Pi's OTG/data port is the micro-USB port closest to HDMI; the other
micro-USB port is for power. A charge-only USB cable will not provide data.
Windows support is aimed at Windows 10/11 built-in RNDIS. On Linux, the host
kernel must include or load `rndis_host`. Host Internet Connection Sharing
must be enabled on the host's internet-facing adapter for the Pi to use that
host's internet; without it, the stable direct USB link still works.

Useful diagnostics after setup:

```sh
sudo raspi0-gadget-setup status
systemctl status raspi0-usb-gadget raspi0-usb-ics raspi0-remote
journalctl -u raspi0-usb-gadget -u raspi0-usb-ics -u raspi0-remote
```

The implementation follows the USB gadget and NetworkManager approach used by
Raspberry Pi OS Trixie. See the [Raspberry Pi USB gadget Trixie notes](https://github.com/raspberrypi/rpi-usb-gadget/tree/pios/trixie)
and [Raspberry Pi NetworkManager documentation](https://www.raspberrypi.com/documentation/configuration/networkmanager.md).

## Standalone build and HID-free testing

On a development machine with C++17, CMake, and json-c:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/raspi0-remote --port 8080 --data-dir ./data --web-root ./web
```

Open `http://<server-computer-LAN-IP>:8080` on another computer on that
network; allow TCP port 8080 through the server firewall. If the `/dev/hidg*`
files are missing, the server prints the corresponding reports as hex rather
than sending them.

## Code layout

- `src/main.cpp` handles process startup and dependency construction.
- `src/http_server.cpp` owns HTTP parsing and socket lifecycle.
- `src/application.cpp` routes static pages and delegates feature API routes.
- `src/harp_controller.cpp` owns harp sequence loading, state, and execution.
- `src/spell_controller.cpp` owns spell data validation, layout persistence,
  and spell casting.
- `src/hid.cpp` contains the USB keyboard/mouse report implementation.
- `include/raspi0/hid.hpp` is the canonical typed registry for keyboard keys,
  modifiers, and mouse buttons. Game controllers use these enums rather than
  embedding numeric HID usages.

The controllers depend on the `IHidDevice` interface, so they can be tested
with a mock device without writing to USB gadget devices. New web features
should be implemented in their own controller and route module, leaving the
HTTP server and process entry point focused on infrastructure.

## Current functionality

- `/` links to the two controllers.
- `/gow3` runs the configured harp steps automatically or waits for a prompted
  confirmation at each step; Stop cancels either mode.
- `/hogwarts-legacy` casts a spell using the selected set and slot.
- `/hogwarts-legacy/edit` selects, clears, and swaps spell slots and saves the
  layout.
- `/api/gow3/state` reports sequence state for the browser's lightweight poll.

The web API intentionally remains limited to the fixed game controls already
present in `existing_python`; it does not expose a general-purpose keystroke or
command endpoint.

## Network and package split

Keep the network/gadget setup as a separate, manually installed system package:
it changes boot configuration and USB gadget composition and may need a reboot.
The web-interface package should depend on that package, install this binary and
its data, and enable `raspi0-remote.service`.

The intended access path is:

1. Configure the Pi USB gadget as composite HID plus USB Ethernet. Give the
   point-to-point link stable addresses so a connected computer can open the
   interface without ARP discovery.
2. Configure the Pi's Wi-Fi as an access point for phones and other clients,
   with the interface reachable at the AP gateway. The USB Ethernet link can
   separately carry host-provided internet for package updates.
3. Install updates from signed/versioned release packages rather than running
   `git pull` on every gadget start. Keep writable user settings outside the
   release directory. A release updater should fail offline without preventing
   the already-installed service from starting and should retain a rollback.

USB Ethernet gadget mode and the AP can run concurrently on Pi Zero W/Zero 2 W,
but the exact network package depends on the Pi model, Raspberry Pi OS release,
and whether the computer provides internet sharing. This project deliberately
does not alter boot files or configure networking; those steps belong in the
manual setup package.

## Dependency

The server links to `json-c` for reading and validating the editable JSON
configuration. On Raspberry Pi OS, package the matching runtime library as an
explicit dependency (typically `libjson-c5`). The CMake build also requires the
development package.
