# Sensorlane

Sensors on a dashboard, drawn as a profile on a dedicated screen. A Linux (KDE Plasma, Wayland) app written in Qt 6 / C++.

Status: phases 0 to 4 and 6 are built (sensors, the panel, the editor, Home Assistant). Phase 7 (install, packaging) is in progress. See `docs/plan.md`.

## Install

Needs Qt 6 (qt6-base, qt6-websockets) and a C++ compiler. On Arch/CachyOS: `sudo pacman -S qt6-base qt6-websockets base-devel`.

```
./install.sh
```

This builds the release, copies the program to `~/.local/bin/sensorlane`, a starter profile to `~/.local/share/sensorlane/`, and adds "Sensorlane" to the application menu. Nothing needs root. `./uninstall.sh` removes those files; your settings in `~/.config/sensorlane` stay.

The CPU package power reading needs one root step, which the installer prints at the end:

```
sudo scripts/root/install-root-sensors.sh
```

## Build

Needs Qt 6 (qt6-base) and qmake. Nothing else.

```
mkdir -p build && cd build
qmake6 ../sensorlane.pro
make -j$(nproc)
```

## Use

```
./bin/sensorlane ../examples/demo.json                 # start the app: the panel and the tray icon
./bin/sensorlane --editor [profile.json]               # open the editor (in the running app, if there is one)
./bin/sensorlane --render-once out.png ../examples/demo.json
./bin/sensorlane --list-sensors                        # the sensors on this machine, with values
./bin/sensorlane-tests                                 # tests
```

The app runs in the tray and shows the panel. There is one process: a second start hands its request to the running app instead of starting another. The profile the panel shows is remembered (`~/.config/sensorlane/settings.json`).

**Panel.** A borderless window that shows the profile. Drag anywhere to move it, and drag its bottom-right corner to resize. Its size, position and "Always on top" setting are saved to `~/.config/sensorlane/desktop.json`. The panel does not appear in the taskbar. Right-click it for: Pause / Resume (stops sensor polling and the Home Assistant connection), Edit profile, Show panel, Always on top, Restart position (puts the panel back at the top-left of the main screen, for when it is stuck off-screen), Start with the system, and Quit.

**Tray icon.** Left-click shows or hides the panel. Right-click has the same menu as the panel.

The panel's position, and its keep-above and taskbar settings, are set through KWin (Wayland does not let an app place its own window). A small KWin script does this and reports the position back to the app. Closing the panel hides it; the app keeps running.

Stop the app from its tray menu (Quit), or with `pkill -x sensorlane`.

## Editor

```
./bin/sensorlane --editor [profile.json]     # a new profile if no file is given
```

- Click an item to select it. Drag it to move it; drag a handle to resize it. Arrow keys nudge (Shift for ten steps).
- Left: the items, front at the top. Forward, Backward, Duplicate and Delete work on the selected item.
- Right: the properties of the selected item. A sensor is set with Pick… (a sensor list with a filter).
- Insert adds a Text or Rectangle item. Sensor item (Ctrl+I) opens the picker to add a bar, gauge, graph or text bound to a sensor.
- Undo and redo (Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y). Every change is one undo step; a drag is one step.
- Save, Save As, Open, New in the File menu. The title shows * when there are unsaved changes.
- The panel only changes when you save. Editing shows in the editor's preview alone.
- The editor's window size and the width of its panels are remembered (`~/.config/sensorlane/editor.ini`).
- The Canvas panel (top right) sets the name, the width and height, the background colour, and a background picture. The fit is cover (fills, cropped), contain (whole picture) or stretch. The picture is stored as the absolute path it was chosen from, so a profile moved to another machine needs the picture moved too.

## Root reading (optional)

CPU package power (RAPL) is root-only by default. Run this once, and it stays after reboots:

```
sudo sh scripts/root/install-root-sensors.sh
```

It makes RAPL's energy counter readable with a udev rule. Nothing else runs as root. NVMe life remaining is read through UDisks, which needs no root.

## Home Assistant

Set the address and the access token from the tray or panel menu: **Home Assistant…**. The token goes into KWallet, the KDE secret store, and is never written to a file. The address goes into `~/.config/sensorlane/homeassistant.json`. The same can be done in a terminal, where the token is typed without echo:

```
~/.local/bin/sensorlane --set-ha-token
```

Create the access token in Home Assistant under your profile, "Security", "Long-lived access tokens".

Entity states come over Home Assistant's WebSocket (subscribe_entities, the same as the InfoPanel plugin), so a change arrives within a moment. Every entity becomes a sensor under `ha/<entity id>` (a number when its state is a number, text otherwise). In the editor, a Button item (Insert > Button) calls a service when pressed on the desktop window: set its entity and service (for example `light.toggle`), and tick "Ask before running" to be asked first. The token is only sent to the Home Assistant address, in an Authorization header.

A token that an earlier version kept in `homeassistant.json` is moved into KWallet the first time the app starts, and removed from the file.

## Profiles

A profile is a JSON file (`"format": "sensorlane.profile/1"`): a canvas size, a background, and a list of items. Items are `text`, `rect`, `bar`, `gauge` and `graph`. The numeric items bind to a sensor key (`cpu/total`, `mem/used_percent`, `hwmon/...`) and a statistic (`now`, `min`, `max`, `avg`). See `examples/demo.json` (sensors every machine has, plus `sun.sun` from Home Assistant) and `examples/starter.json` (system sensors only).

## Sensors

Sensors are read from `/sys` and `/proc` as the normal user, with no extra packages. Only the sensors a profile uses are read. Sources: hwmon chips (temperatures, fans, voltages, power, clocks), thermal zones, CPU load and clocks, memory and swap, uptime, disks (rates, busy, usage), network (state and rates), and AMD GPUs (usage and VRAM).

Not available without root or a kernel driver on the test machine: board fan speeds and voltages (no Super I/O driver is loaded), CPU package power (RAPL is root-only), and SMART data.

## AI-generated code disclaimer

This project was written with AI assistance (Claude Code). The author has not reviewed all of the code. Read it before relying on it, especially the D-Bus, KWin script and tray menu parts, and the handling of the access token. Use at your own risk.

## Licence

Copyright (C) 2026 Shainure.

Sensorlane is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. See `LICENSE`.

Sensorlane comes with no warranty. Use it at your own risk: it reads sensors and can call Home Assistant services, which you configure yourself.
