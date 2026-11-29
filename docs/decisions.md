# Decisions

Open questions for the user. Answer with the option numbers (Tier 1, then Tier 2 where it depends on Tier 1).

## Name (suggestions)

Working name in the folder: `infopanel-linux-port`. Options for the project name:

- **1.1 PanelLinux** (plain; says what it is)
- **1.2 Dashkit** (short; "dashboard kit")
- **1.3 SensorDeck** (suggests sensors and a deck of panels)
- **1.4 Panelkin** (kin of InfoPanel; avoids implying an official port)
- **1.5 KDash** (KDE dashboard; short for a CLI and a package name)

Note: a name that contains "InfoPanel" implies affiliation, so it's better avoided. Using a different name also keeps us clear of their trademark.

## Tier 1: language and UI stack

- **1.1 .NET 10 with SkiaSharp** (Recommended for a port of this kind). Same language and rendering library as InfoPanel 2.0, so the design ideas, goldens and panel protocols carry over directly. Qt integration on KDE would need extra work.
- **1.2 Qt 6 / C++** (native KDE look, layer shell and KWin integration are direct). Has to re-implement the sensor model and the panel protocols.
- **1.3 PySide6 / Python** (same stack as HASS Companion, fastest to iterate). Slower for rendering and USB work, and the packaging is more fragile.

## Tier 2: compatibility with InfoPanel 2.0's format (depends on 1.x)

Only if 1.1 or 1.2 was chosen:

- **2.1 Our own format** (Recommended for now). No dependency on a beta format; we can still read 1.x profiles later.
- **2.2 Follow InfoPanel 2.0's `spec/`** (wait for it to be frozen). Lets profiles move between InfoPanel and us, but it ties us to their roadmap.
- **2.3 Read 1.x XML profiles only** (import, no export). Useful if the user has 1.x profiles to bring over.

## Tier 2: editor (depends on the format choice)

- **3.1 Our own editor, minimal first** (Recommended). Built in the chosen stack; Phase 4.
- **3.2 Browser editor with our own local engine.** Needs a web client; the hosted one at `app.infopanel.net` has no published source, so that is not an option unless its author agrees.
- **3.3 Edit profiles in a text file first** (no editor until later). Fastest to start, slowest for the user.

## Tier 1: first output (for Phase 3)

- **4.1 Desktop window first** (Recommended). Easiest to see working on this machine.
- **4.2 USB panel first.** Needs a panel to test with. Ask whether the user has a BeadaPanel or Turing panel.

## Answers

- **Stack (Tier 1): Qt 6 / C++** (answered 2026-11-29). Numbered 1.1 in the findings file, which lists the recommended option first; the list above keeps the original numbers.
- **Format (Tier 2): our own format** (2.1, answered 2026-11-29). This is a new app, not an InfoPanel fork: no claim of InfoPanel compatibility, and no design tied to `spec/`. Reading 1.x profiles later stays possible as a separate import.
- **Editor: our own, minimal first** (3.1, answered 2026-11-29). Qt, Phase 4.
- **First output: desktop window** (4.1, answered 2026-11-29). USB panels are out of scope and are not considered for this app.
- **Window behaviour (from the user):** borderless, resizable, and draggable so the user can arrange it. Modelled on the HASS Companion panel, which is borderless and has resize.
- **Name: Sensorlane** (chosen by the user, 2026-11-29). GitHub name search: no repo named Sensorlane. Not checked: trademarks, package registries, the KDE namespace.
- **Scope change (user, 2026-11-29):** the app is not only sensors. It also has **quick actions**: buttons that trigger behaviour. First target is Home Assistant (for example, toggle an entity). System actions (for example, running a command) may come later. This makes HA write calls (services) part of the app, so the read-only HA plan in `findings.md` section 6 no longer applies as written. Action safety (confirmation, allowlists) needs its own decision.
- **First release scope: sensors plus Home Assistant quick actions only** (user chose 1.1, 2026-11-29). No system commands yet. This moves Home Assistant from the optional Phase 6 into the first release, so `plan.md` needs revising once the remaining decisions are in.
- **Action confirmation: per-button setting** (2.1, answered 2026-11-29). Each button is either "run now" or "ask first". Toggles can run at once; anything that could cause harm asks first.
- **Sensors for the first release: 7.1** (user chose 7.1, 2026-11-29): CPU, memory, GPU, temperatures, drives, network, uptime.
- **Template check:** the user's Windows profile `Megu_red-1795690400.infopanel` (a zip, `/mnt/staging-sdb/Migration/manual backups/`) has 55 sensor items with about 70 bindings. Most map to 7.1. Not covered on this machine as-is: board fan RPM and board voltages (Super I/O `nct6701d`, no driver loaded), CPU package power (RAPL, root-only), SMART "remaining life" (needs `smartctl`, root for most disks), and disk "Total activity" as busy percent (we have rates). The profile also binds seven Home Assistant entities (a 3D printer and an `input_number`), which is a separate question: see the open Tier 2 block.
- **Home Assistant entities as sensors: yes, in the first release** (7.1.1.1, answered 2026-11-29). Buttons can show live state, and the same entities serve the actions.
- **Licence: GPL-3.0-or-later, `LICENSE` file, no CLA** (9.1, answered 2026-11-29).
- **Temporary replacement:** emaspa's InfoPanel-linux (`infopanel-bin` 0.4.9) is built as a package for evaluation, not for use as our app.
- **Desktop window: normal borderless window, moved and resized by KWin** (user chose 1.2, 2026-11-29). Layer shell was tried and removed: a layer surface stays on its screen, and on this session the bottom layer is hidden behind the wallpaper. The position is not saved (Wayland); the size is. Screen pinning, if wanted, comes later as a KWin rule.
- **Output requirement:** the window is borderless, and it goes to a dedicated screen. Layer shell (background layer, sized to the output) is the first target; a frameless Qt window on a KWin rule is the fallback. See `findings.md` section 7.

## Other questions

- Do you have a USB panel to test with? (Model, if any.)
- Which sensors matter most for the first release (CPU, GPU, memory, drives, network, others)? Which GPU is in the machine?
- Should the Home Assistant part be in the first release or after it?
- Licence: GPL-3.0-or-later (default for this project, since InfoPanel is GPL-3.0). Confirm.
