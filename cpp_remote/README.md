# raspi0-remote

A separate C++ replacement for the Flask UI in `existing_python/`. It serves a
mobile-friendly web interface, sends the same fixed game inputs to `/dev/hidg0`
and `/dev/hidg2`, and keeps Hogwarts spell layouts in a writable data directory.
The browser uses plain HTTP requests and 500 ms polling; it does not need Flask,
Socket.IO, or a Python runtime.

## Build and run

Build on Debian/Raspberry Pi OS with a C++17 compiler, CMake, and json-c:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

For a local smoke test from this directory:

```sh
./build/raspi0-remote --port 8080 --data-dir ./data --web-root ./web
```

Open `http://<device-address>:8080`. When `/dev/hidg0` or `/dev/hidg2` is
missing, HID reports are printed as hex to the service's standard output and
the request continues, allowing the UI to be tested on a regular computer.
Other device errors, such as permission failures, remain explicit errors.

To try it from another computer on the same network, run the command above on
the host that will serve the UI, then open
`http://<host-LAN-IP>:8080` in the other computer's browser. The host firewall
must allow TCP port 8080. Buttons will print reports on the server host rather
than sending keystrokes when the HID device files are absent.

The executable is one service binary, but the web pages/icons and mutable JSON
files are separate package data so they can be managed and updated safely.
`packaging/install.sh` installs the binary, web assets, defaults, and systemd
unit, seeds `/var/lib/raspi0-remote` only when configuration files are absent,
and enables the service. Run it as root after building. Runtime spell edits
remain in `/var/lib/raspi0-remote` and survive application upgrades.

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
