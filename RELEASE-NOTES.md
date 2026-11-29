# Sensorlane 0.3

First release for a second person to install (see `README.md`, "Install").

## What it does

- Sensors from `/sys` and `/proc` as the normal user: hwmon, CPU, memory, disks, network, AMD GPU, uptime, clock. CPU package power and NVMe life need one optional root step (`scripts/root/install-root-sensors.sh`; NVMe life is read without root through UDisks).
- Home Assistant: entities as sensors and text, live over WebSocket, quick-action buttons that call services (with an optional confirmation). The token is kept in KWallet; a settings dialog sets the address and token.
- Panel: a borderless window with your profile. Drag to move, drag the corner to resize. Position, size and always-on-top are remembered. Not shown in the taskbar. Restart position puts it back in the middle of the screen.
- Tray icon with the same menu as the panel: Pause or resume (also stops Home Assistant), Edit profile, Show panel, Always on top, Restart position, Home Assistant settings, Start with the system, Quit.
- Editor: items (text, rectangle, bar, gauge, graph, button), undo and redo, picture backgrounds, units and decimals per sensor. The panel changes only when a profile is saved. Window size and panel widths are remembered.
- Only one copy runs. Starting it again opens the editor in the running copy.

## Install

```
cd <folder> && ./install.sh
```

Needs Qt 6 (qt6-base, qt6-websockets) and a C++ compiler. Installs to `~/.local/bin`, with a menu entry. `./uninstall.sh` removes it and keeps the settings in `~/.config/sensorlane`.

## Known limits

- Built and tested on KDE Plasma 6 (Wayland). The panel's position and taskbar behaviour rely on KWin; other desktops are not supported.
- Some board fan and voltage sensors have guessed names from the old InfoPanel template (fan1 to fan4, in2). Their names are to be corrected.
- The Home Assistant token dialog and the one-time token move were tested here with the stored token; a token typed into the dialog was not tested end to end.
- Not included: USB panels, screen placement of the panel, Windows and macOS.

## Licence

GPL-3.0-or-later. Copyright (C) 2026 Shainure. No warranty. See `LICENSE`.
