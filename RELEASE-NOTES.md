# Sensorlane 0.3

The first release for installing on another machine. The full documentation is in `README.md`.

## What it does

- **Sensors** from `/sys` and `/proc`, as your normal user: CPU load and clocks, memory and swap, disks, network, AMD GPUs, hwmon chips, uptime and the clock. CPU package power and NVMe life need one optional root step for RAPL (`scripts/root/install-root-sensors.sh`); NVMe life is read without root through UDisks.
- **Home Assistant:** entities as sensors and text, live over WebSocket. Quick-action buttons call services, with an optional confirmation. The token is kept in KWallet, never in a file; the **Home Assistant…** dialog sets the address and token. An older token in the config file is moved to KWallet at the first start.
- **Panel:** a borderless window with your profile. Drag to move, drag the corner to resize. Position, size and always-on-top are remembered. It is not shown in the taskbar. Restart position puts it back in the middle of the main screen.
- **Tray icon** with the same menu as the panel: Pause or resume (also stops Home Assistant), Edit profile, Show panel, Always on top, Restart position, Home Assistant settings, Start with the system, Quit. Quit closes the editor first, so unsaved changes can be cancelled.
- **Editor:** text, rectangle, bar, gauge, graph and button items; undo and redo; picture backgrounds; units and decimals per sensor. The panel changes only when a profile is saved. The editor remembers its window and panel sizes.
- **One copy only:** starting it again opens the editor in the running copy.
- **Profiles:** a demo, a starter profile with system sensors only, and a port of an InfoPanel 1.x template. `scripts/import_infopanel_v1.py` converts InfoPanel 1.x profiles, a one-off tool that writes a report of anything it had to guess.

## Install

Needs Qt 6 (qt6-base, qt6-websockets), a C++ compiler, and KWallet for the Home Assistant token.

```
./install.sh
```

Installs to `~/.local/bin/sensorlane`, with a menu entry, and needs no root. `./uninstall.sh` removes the installed files and keeps the settings in `~/.config/sensorlane`.

## Known limits

- Built and tested on KDE Plasma 6 (Wayland). The panel's position, taskbar and keep-above behaviour rely on KWin; other desktops are not supported.
- Some board fan and voltage sensor names are guesses carried over from the InfoPanel template (fan1 to fan4, in2). They need correcting on your machine.
- A token typed into the Home Assistant dialog has not been tested end to end; the stored token and the move from the config file have been.
- Not included: USB LCD panels, placing the panel on a chosen screen, Windows and macOS.

## Licence

GPL-3.0-or-later. Copyright (C) 2026 Shainure. No warranty. See `LICENSE`.
