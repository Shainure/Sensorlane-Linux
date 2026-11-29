# Investigation and development plan

The project is built in phases. Each phase ends with something the user can see working, and the next phase only starts after that.

## Phase 0: Decisions (before any code)

Answer these in `docs/decisions.md`:

1. Project name (options are listed there).
2. Language and UI stack.
3. Compatibility path: our own format, or follow InfoPanel 2.0's `spec/` format (and whether to wait for its freeze).
4. Editor: our own, or the browser approach (depends on 3).
5. Scope of the first release: which sensors, which output (desktop window, USB panel, or both).
6. Home Assistant: optional module, or later.

Exit: decisions recorded, `CLAUDE.md` updated with the build and test commands.

## Phase 1: Investigation (read-only)

Goal: know exactly what we need to re-create, and what the data looks like on this machine. No code is written in this phase except small probes in a scratch folder.

1. **Sensor model.** How InfoPanel 2.0 names sensors (`infopanel:/linux/hwmon/...`), how values are sampled, what "in use" demand-driven reading means, and the Linux reader code (`InfoPanel.Core/Sensors/Linux/`).
2. **Sensor coverage on this machine.** List hwmon chips and thermal zones here (`/sys/class/hwmon`, `/sys/class/thermal`), the GPU (AMD or NVIDIA: which interface), memory, drives, network, uptime. Record what is missing and what needs an extra tool.
3. **Profile model.** The 1.x XML profile and 2.0 document format: items, layout, positions, fonts, the sensor binding. Decide what a profile needs to hold for our MVP.
4. **Rendering.** SkiaSharp usage in 2.0 (`InfoPanel.Core` renderer, goldens), text and font handling on Linux, the item kinds we need first (text, sensor text, gauge, graph, bar, image).
5. **USB panels.** The BeadaPanel and Turing drivers in 2.0: protocol, init sequence, frame format, brightness, screen-off. Check `libusb` and the udev rules on this machine. Find a device to test on, or plan for the virtual panel.
6. **Home Assistant.** Re-read the 1.x plugin's `ARCHITECTURE.md`, and check the WebSocket messages it uses against a real HA instance (read-only calls only).
7. **Desktop windows.** How to draw a window on Wayland (layer shell, as in HASS Companion; or a normal window). Check the KDE constraints found in HASS Companion.

Exit: a short write-up in `docs/findings.md` with what each item needs, what is missing on this machine, and a list of open questions for the user.

## Phase 2: Core engine on Linux (MVP, no USB, no HA)

- Sensor providers for hwmon, thermal zones, memory, CPU, drives, network, uptime. Reads only; no privileges.
- A profile format (ours, or the chosen spec) with load and save.
- Renderer that draws a profile to an image from the current sensor values.
- Test with fixtures (recorded `/sys` trees) and the real machine.

Exit: the user sees a live image of a profile on this machine, updated every second.

## Phase 3: Desktop output (done 2026-11-29; screen pinning dropped)

Built as a normal borderless window, moved and resized by KWin (see `decisions.md`). Tested by the user: drag and resize work. Position, size and always-on-top are remembered; Restart position puts it back in the middle of the screen. Placing it on a chosen screen was dropped: the position memory covers it.

- Show the rendered profile in a desktop window, on a chosen screen and position, with the same placement logic as HASS Companion (taskbar aware) if that fits.
- Click-through, always-on-top options as needed.

Exit: the profile is visible on the desktop, placed correctly, and updates live.

## Phase 4: Editor (built 2026-11-29, the user chose the full version 4.2; tested by the user; the panel changes only on save)

- Depends on decision 4. Either our own editor (minimal first: add items, move, edit properties, save), or the browser approach.
- Undo and redo.

Exit: a profile can be made and changed without editing files by hand.

## Phase 5: USB panels (dropped 2026-11-29: not considered for this app)

- BeadaPanel first (largest share of InfoPanel's users), then others if wanted.
- udev rules, libusb access, frame push, brightness, screen-off on exit.

Exit: a USB panel shows a profile on this machine.

## Phase 6: Home Assistant (built 2026-11-29: entities as sensors, quick-action buttons, token in KWallet, settings dialog; tested against a fake server and used with a real instance by the user)

- Discovery (REST and registry WebSocket), `subscribe_entities` live state, dirty-value push into the sensor model.
- Entities usable as sensors and text in a profile.
- Token stored in KWallet (as in HASS Companion), config file as an alternative.

Exit: a profile shows a Home Assistant value that updates live.

## Phase 7: Packaging and polish (in progress: install.sh and uninstall.sh, menu entry and icon, starter profile, README; to do: release)

- Install script (as in HASS Companion), menu entry, autostart setting.
- README, licence and disclaimer, release.

Exit: a release that a second person can install.

## Not planned yet

- Windows and macOS support, plugins (.NET), video, weather, Spotify and other 1.x plugins. Revisit after Phase 7.
