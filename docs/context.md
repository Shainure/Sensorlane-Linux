# Base context: InfoPanel

Gathered from the InfoPanel repository, read-only. Versions and facts below were checked against the tags in that repository on 2026-11-29.

## Versions

| Line | Tag | Stack | Platforms | Notes |
|---|---|---|---|---|
| 1.x | `1.4.0-preview.4` (branch `1.4.x`) | C#, .NET 8, WPF | Windows only | Stable line. Preview of the next 1.x. |
| 2.0 | `2.0.0-beta.2` (branch `2.0.x`) | C#, .NET 10, SkiaSharp | macOS, Windows; Linux partly | Rewrite. Beta. Huge change: about 2,900 files from 1.4. |

The local checkout is on `1.4.x`, at `1.4.0-preview.3` plus later commits. It doesn't contain the 2.0 code on its branch.

## What InfoPanel does

InfoPanel reads the computer's sensors and draws them on a small USB screen or in a window on the desktop. Users lay out a profile (a "panel" design), with text, live values, gauges, graphs, bars, donuts, tables, images, SVG, GIFs and so on. The same profile can drive a USB panel and/or a desktop window.

Key features (1.x README, and 2.0 README where it differs):

- **Data sources:** HWiNFO shared memory (Windows), LibreHardwareMonitor (built in, Windows; 2.0 also on macOS), hwmon and thermal zones from `/sys` (2.0 on Linux), the clock, drives, network interfaces, public address, uptime, busiest processes, weather (needs a configured service), volume (Windows and macOS), and .NET plugins.
- **Display targets:** USB LCD panels (BeadaPanel, TURZX/Turing, Thermalright and others in 2.0), and desktop overlay windows (1.x Windows; 2.0 macOS and Windows).
- **Editor:** 1.x is a WPF designer inside the app. 2.0 has a **browser editor** at `app.infopanel.net` that talks to the local engine. The engine's own web client is not in the 2.0 repository.
- **Profiles:** many profiles, undo and redo, media (images, GIFs, video through FFmpeg), presets.
- **Plugins:** .NET plugin SDK, each plugin in its own process, talking JSON-RPC over named pipes (1.x), and IPC interfaces in 2.0.

### 2.0 Linux status (from `docs/agents/linux.md`, README platform table)

- Sensor source for hwmon and thermal zones reads `/sys` as a normal user, polled every second.
- System info on Linux (uptime, CPU busy share from `/proc/stat`, memory).
- Now Playing via MPRIS on the session bus (for plugins).
- USB panels: need the system's libusb; build from source.
- Not on Linux yet: desktop windows, the menu (tray), volume, a packaged download (build from source only).

## Architecture notes

### 1.x (WPF, Windows)

- MVVM with a Generic Host (`Microsoft.Extensions.Hosting`) and WPF-UI navigation. Singletons with `Lazy<T>` for config, shared model, display windows, sensor monitors, USB panel tasks, web server.
- `DisplayWindowManager` runs overlay windows on a dedicated STA thread.
- `BackgroundTask` base class for long-running services.
- Display items: `DisplayItem` hierarchy (text, sensor, clock, calendar, table, images, charts, gauge, shapes, group container).
- Drawing: `SkiaGraphics` (primary, SkiaSharp), `AcceleratedGraphics` (DirectX), orchestrated by `PanelDraw`.
- Config and profiles are **XML** files under `%LOCALAPPDATA%/InfoPanel/`.

### 2.0 (engine + browser UI)

- One **headless engine** on `127.0.0.1:{port}` serves a REST API, a WebSocket (`/ws`, live preview frames) and static files for the web client. The client has no renderer or model of its own; it only edits through the API and shows engine frames.
- **Preview equals panel:** frames come from the runtime's tick snapshot, and the test suite checks the WS frames pixel for pixel against a direct draw.
- Documents are stored under `Documents/` (its own format), with undo, redo, dirty state and saving owned by the engine.
- Versioned formats in `spec/` (JSON schemas, `openapi.json`, docs, examples). Still drafts until the first engine release, when they freeze.
- Security: binds `127.0.0.1` only, tokens (session token per start, integration tokens with `read`/`edit` scopes), CSP and security headers, bounded imports.
- Panel drivers: `InfoPanel.Panels.*` projects (BeadaPanel, Thermalright, Thermaltake, Jonsbo, JL, Turing, Virtual), each a driver with USB matches, a probe and an open session, through an SDK (`IPanelDriver`, `IPanelSession`, `IPanelDevices`). Panel packages have a `panel.json` and udev rules are part of packaging.
- Logging with Serilog; crash reporting through Sentry only when the build is given a DSN.

## Home Assistant plugin (1.x, v0.6.2)

`InfoPanel.HomeAssistant` (repository `InfoPanel.HomeAssistant/`). Architecture from its `ARCHITECTURE.md`:

1. **Discovery** (on Reload only): entity and device registries over the HA WebSocket, plus `GET /api/states`, then an entity selection engine and a grouper.
2. **Live state:** a persistent WebSocket with `subscribe_entities`, cached in a state stream.
3. **Polling** on a user interval pushes only changed (dirty) values into InfoPanel entries.
4. The plugin never touches the UI; it registers `IPluginSensor` and `IPluginText` objects.

This is the closest existing design to what we would build for the optional Home Assistant source.

## Licensing and contribution

- InfoPanel code is **GPL-3.0** in both 1.x and 2.0 (`LICENSE` in both).
- The 2.0 repository has a **Contributor License Agreement** (`CLA.md`, Harmony Individual CLA, granting the maintainer broad relicensing rights). That is the maintainer's choice for their project. We do not adopt it.
- Consequence for us: reading the code for ideas is fine. Copying or adapting code makes our project GPL-3.0 (we planned that anyway).

## Things to check or decide (see `docs/decisions.md` for options)

- Whether the 2.0 `spec/` formats will be frozen and stable enough to target (beta today).
- Whether the hosted editor at `app.infopanel.net` could be used with our own engine. Its source is not in the repository.
- What our editor is: our own, a native Qt/KDE one, or the browser approach.
- Which language and UI stack: .NET 10 with SkiaSharp (close to InfoPanel), or Qt 6 / C++ or PySide6 (close to our other project and KDE).
