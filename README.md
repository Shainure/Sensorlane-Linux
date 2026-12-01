# Sensorlane

Sensors on a panel. Sensorlane shows live readings from your computer and from Home Assistant as a profile you design: a borderless window on your desktop, with a tray icon and an editor to change the layout.

It is written in Qt 6 / C++ for Linux, and built and tested on KDE Plasma 6 (Wayland) on CachyOS. A one-off script converts InfoPanel 1.x profiles (see "Importing an InfoPanel 1.x profile").

![The demo profile on the panel](examples/demo.png)

## Features

- **Live sensors** from `/sys` and `/proc`, as your normal user: CPU load and clocks, memory and swap, disks, network, AMD GPUs, hwmon chips (temperatures, fans, voltages), uptime and the clock. CPU package power and motherboard fans and voltages need a kernel module, set up by one optional root step (see below).
- **Home Assistant:** entities as sensors and text, live over WebSocket. Quick-action buttons call services, with an optional confirmation.
- **The panel:** a borderless window. Drag it anywhere, and drag its corner to resize. Its position, size and always-on-top setting are remembered. It stays out of the taskbar.
- **The tray icon:** the same menu as the panel. Pause or resume (also pauses Home Assistant), Edit profile, Show panel, Always on top, Restart position, Home Assistant settings, Start with the system, and Quit.
- **The editor:** text, rectangles, bars, gauges, graphs, buttons and pictures. Undo and redo. Picture backgrounds, and transparent ones. Units and decimals per sensor. The panel changes only when you save.
- **One copy:** starting Sensorlane again opens the editor in the running copy.

## Requirements

- KDE Plasma on Wayland. The panel's position, keep-above and taskbar behaviour use KWin, which Wayland apps cannot do themselves. Other desktops are not supported.
- Qt 6 (qt6-base, qt6-websockets), a C++ compiler, and `qmake6`. On Arch/CachyOS: `sudo pacman -S qt6-base qt6-websockets base-devel`.
- KWallet, for the Home Assistant token (KDE's default).

## Install

```
./install.sh
```

This builds the release, copies the program to `~/.local/bin/sensorlane`, copies a starter profile to `~/.local/share/sensorlane/`, and adds "Sensorlane" to the application menu with its icon. It needs no root.

`./uninstall.sh` removes those files. Your settings in `~/.config/sensorlane` stay.

The root step is optional, and it is run once, as root, from the project folder:

```
sudo sh scripts/root/install-root-sensors.sh                    # CPU package power (RAPL)
sudo sh scripts/root/install-root-sensors.sh --board nct6775    # the motherboard's fans and voltages too
```

It adds a udev rule that makes RAPL's energy counter readable. With `--board`, it also loads the named kernel module now and at every boot, so the motherboard sensors come back after a reboot. Nothing else runs as root. NVMe life remaining is read through UDisks, which needs no root.

The board's module depends on the motherboard. Run `sudo sensors-detect` (from the `lm_sensors` package) to find it, or try `nct6775` for Nuvoton chips, then check `sensorlane --list-sensors` for fan readings.

## Build and test

```
mkdir -p build && cd build
qmake6 ../sensorlane.pro
make -j$(nproc)
./bin/sensorlane-tests
```

The tests build fixture folders for `/sys` and `/proc`. One test reads this machine's real `/sys` and `/proc`.

## Using Sensorlane

```
sensorlane [profile.json]                 # start: the panel and the tray icon
sensorlane --editor [profile.json]        # open the editor (in the running copy, if there is one)
sensorlane --list-sensors                 # the sensors on this machine, with their values
sensorlane --render-once out.png profile.json   # one frame to a PNG
sensorlane --set-ha-token                 # store the Home Assistant token (typed without echo)
```

With no profile given, the panel shows the last profile you used, or the starter profile.

**Panel.** Drag it to move it. Drag its bottom-right corner to resize it. Right-click for the menu. Closing it hides it; the app keeps running.

**Tray icon.** Left-click to show or hide the panel. Right-click for the menu, which has the same items as the panel's.

**Quit** closes the editor first, so unsaved changes can still be cancelled, and then exits.

Pause stops sensor polling and the Home Assistant connection. Resume starts them again.

## Editor

- Click an item to select it. Drag it to move it, and drag a handle to resize it. Arrow keys nudge it (Shift for ten steps).
- The left list has the items, front at the top. Add, Up, Down, Duplicate and Delete work on the selected item.
- The right side has the properties of the selected item. A sensor is set with Pick…, which opens a filterable list.
- Insert > Sensor item (Ctrl+I) adds a bar, gauge, graph or text bound to a sensor. Insert > Button adds a Home Assistant button.
- Undo and redo: Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y. Each change is one undo step, and a drag is one step.
- Save, Save As, Open and New are in the File menu. The title shows `*` when there are unsaved changes.
- Insert > Image adds a decorative picture with no sensor. Its Picture section sets the file, the fit (as for the background), and the opacity.
- The background colour has an alpha channel: a transparent background shows what is behind the desktop window. The editor's preview shows transparency as a checkerboard.
- The canvas panel sets the name, the width and height, the background colour, and a background picture. The picture fits the canvas as cover (fills and crops), contain (whole picture), or stretch (fills and distorts).
- The editor remembers its window size and the widths of its panels (`~/.config/sensorlane/editor.ini`).

### Several items

Select several items (Ctrl or Shift click) to edit what they share. The Item tab shows the fields every selected item has: a text and a bar share Sensor and Value, but not Track color. A field the items disagree on shows `{multiple}`, and only a field you change is written, to every selected item. Id, Name and Type are for one item. One Undo reverts the whole change ("Font size (2 items)").

### Aligning

The bar above the canvas has icon buttons to align the selection: left, horizontal centre, right, top, vertical middle, bottom. Two or more items are needed; with the canvas as the reference, one item is enough. Distribute spaces three or more items with equal gaps. The reference (three icons at the end of the bar) is the outer edges of the selection, the key item (the one the selection started with, outlined solid on the canvas), or the canvas. Each action is one undo step. Positions are whole pixels. Same width, Same height and Same size copy the key item's size to the other selected items. Fit to value sets the width to the text an item shows now (Fit to text uses the widest value it usually shows). Each field in the Item tab has a restore button that puts its value back to the default.

### Grid and steps

The bar above the canvas has a step button (1, 5, 10, 20 px; it cycles), **Show grid** (Ctrl+G, also in the View menu), the grid **offset**, and an arrow pad. With a step above 1, dragging snaps items to the grid (hold Ctrl to drag freely), and the arrows move each selected item to the next grid line; Shift moves ten lines. A step of 1 means no grid. **Align to selection** puts the grid lines through the selected item's corner. The grid is a guide only: changing it moves no item. The grid is saved in the profile; Show grid is an editor setting and never reaches the panel.

## Profiles

A profile is saved as a **bundle** (`.slp`): a zip with `profile.json` at the root and the pictures in `assets/`. The file is self-contained, so it can be moved or shared as one piece. Save As writes a bundle by default. A plain `.json` profile still loads, and its pictures are read from beside it; Save As can write one if you type the `.json` extension.

A profile has a name, a canvas size, a background, and a list of items. Items are `text`, `rect`, `bar`, `gauge`, `graph`, `button` and `image`. Items are drawn in order, so the first is at the back.

A numeric item binds to a sensor key (for example `cpu/total` or `mem/used_percent`) and a statistic (`now`, `min`, `max` or `avg`). A Home Assistant entity is the key `ha/<entity id>`, for example `ha/sun.sun`.

In a bundle, each picture (the background and each image item) is copied in on save and read back on load, so it never depends on where the file is kept. The canvas panel shows it as `assets/<name>`.

Examples:

- `examples/demo.json`: a demo with sensors every machine has, and `sun.sun` from Home Assistant.
- `examples/starter.json`: system sensors only. The installer copies it to `~/.local/share/sensorlane/`, where the app finds it when no profile has been chosen.
- `examples/megu.slp`: a port of an InfoPanel 1.x template, with its picture inside the bundle.

### Importing an InfoPanel 1.x profile

The app does not read InfoPanel's files. `scripts/import_infopanel_v1.py` is a one-off converter, standard library only. Give it an extracted InfoPanel 1.x profile (the `.infopanel` file is a zip with `Profile.xml`, `DisplayItems.xml` and `assets/`):

```
mkdir -p /tmp/infopanel && unzip -o profile.infopanel -d /tmp/infopanel
python3 scripts/import_infopanel_v1.py /tmp/infopanel ~/sensorlane-import ~/.local/bin/sensorlane
```

The output folder gets a `profile.json`, the picture, and a `report.txt`. Groups are flattened, and sensor names are matched to this machine's sensor keys. Anything unmapped, or only guessed (fan names, for example), is listed in `report.txt` to fix in the editor. The mapping tables are for one machine (disk letters, for instance), so expect to correct them on another.

## Home Assistant

Set the address and the access token from the tray or panel menu: **Home Assistant…**.

- The token is stored in KWallet, the KDE secret store. It is never written to a file. To make a token, open your Home Assistant profile, then Security, then Long-lived access tokens.
- The address is stored in `~/.config/sensorlane/homeassistant.json`.
- A token that an earlier version kept in that file is moved to KWallet the first time the app starts, and removed from the file.
- The token is sent only to the Home Assistant address you set, in an Authorization header.

Entity states come over Home Assistant's WebSocket (`subscribe_entities`, the same as the InfoPanel plugin), so a change arrives within a moment. A Button item calls a service when pressed on the panel. Set its entity and service (for example `light.toggle`), and tick "Ask before running" to be asked first.

## Files

| Path | What it holds |
|---|---|
| `~/.local/bin/sensorlane` | The program (after `install.sh`). |
| `~/.local/share/sensorlane/` | The starter profile. |
| `~/.config/sensorlane/settings.json` | The profile the panel shows, and the other app settings. |
| `~/.config/sensorlane/desktop.json` | The panel's size, position and Always on top. |
| `~/.config/sensorlane/editor.ini` | The editor's window size and panel widths. |
| `~/.config/sensorlane/homeassistant.json` | The Home Assistant address. No token. |
| `~/.config/autostart/sensorlane.desktop` | Present when "Start with the system" is on. |
| KWallet, folder `Sensorlane` | The Home Assistant token. |

## Sensors

Sensors are read from `/sys` and `/proc` with no extra packages, and only the sensors a profile uses are read. Sources: hwmon chips (temperatures, fans, voltages, power, clocks), thermal zones, CPU load and clocks, memory and swap, uptime, disks (rates, busy, usage), network (state and rates), AMD GPUs (usage and VRAM), NVMe life through UDisks, and CPU package power through RAPL (after the root step above).

Motherboard fans and voltages come from the Super I/O chip, and need its kernel module (see the root step above). Without it those sensors show `--`. SMART data is not read.

## Known limits

- The panel's placement needs KWin (KDE on Wayland). It cannot be put on a chosen screen; Restart position moves it to the middle of the main screen.
- Board fan names from the InfoPanel 1.x template are guesses, and need correcting on your machine.
- USB LCD panels are not supported. The InfoPanel 1.x plugins other than Home Assistant are not ported.
- InfoPanel 1.x profiles convert with the script above; the app itself does not open them.

## Credits

Sensorlane takes its idea from InfoPanel, a Windows sensor dashboard. It is a new program: no InfoPanel code is copied into it. Its importer reads InfoPanel 1.x profile files. The Home Assistant parts follow the approach of the HASS Companion, a sister project.

## AI-generated code disclaimer

This project was written with AI assistance (Claude Code). The author has not reviewed all of the code. Read it before relying on it, especially the D-Bus, KWin script and tray menu parts, and the handling of the access token. Use at your own risk.

## Licence

Copyright (C) 2026 Shainure.

Sensorlane is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. See `LICENSE`.

Sensorlane is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY. It reads sensors and can call Home Assistant services that you configure yourself: use it at your own risk.
