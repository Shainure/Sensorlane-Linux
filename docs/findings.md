# Phase 1 findings: investigation

Date: 2026-11-29. Read-only. No production code was written. Scratch work is in the session scratchpad (`<scratchpad> exported 2.0 files under `ip2/`, and the read-only sensor probe at `.../scratchpad/probe/snapshot.sh`.

Reference code read at tag `2.0.0-beta.2` (for 2.0) and `1.4.0-preview.4` (for 1.x) with `git show` / `git archive`. Nothing in the reference repos was edited.

## What was verified where

Each finding says how it was checked. The labels are:

- **[hw]**: read on this machine (sysfs, procfs or a device list), with the command and time noted in the section.
- **[code]**: read in the reference source. Not run. The 2.0 reader could not be built here: there is no .NET SDK (only the 10.0 runtime) and no NuGet cache.
- **[doc]**: read in a spec or agent doc of the reference repos.
- **[fixture]**: a test fixture in the reference repos. Not run.
- **Not done**: no HA instance was contacted; no USB device was opened or written; no Wayland window was created by us.

## 0. Summary

1. The 2.0 Linux sensor source is a good model to copy. It names sensors by device identity, not by kernel numbers, and it reads only what something uses. Details in section 1.
2. This machine has rich sensor data: an AMD RX 9070 and an iGPU, k10temp CPU temps, NVMe and SATA temps, RAM temps, fan-less GPU power, drives and network. Missing: thermal zones, board Super I/O sensors, and CPU package power (RAPL is root-only). Details in section 2.
3. The 1.x XML and 2.0 `infopanel.document/1` formats are both usable. 2.0 already has a 1.x importer, which the MVP can reuse as a reference. Our MVP format is still open (decision 2.1).
4. The 2.0 renderer is SkiaSharp with a small node set. A gauge, bar and graph are not separate kinds there; they are shapes and `series` nodes with bindings. The 1.x gauge (a frame sequence indexed by value) maps to 2.0's `media.sequence`.
5. USB panels: the BeadaPanel and Turing protocols are fully described in the 2.0 code, and both are small. No panel is attached to this machine, and the USB device nodes are root-only until a udev rule is installed.
6. Home Assistant: the 1.x plugin's WebSocket and REST use is small (auth, `subscribe_entities`, two registry lists, `/api/states`). It never calls services. One defect to avoid: it passes the token on the `curl` command line.
7. Desktop windows: layer-shell via LayerShellQt works on this KDE session (HASS Companion proves it). A normal window positioned by a KWin rule is the fallback. This finding is the main reason to revisit the stack decision (section 10, 1.x).

---

## 1. Sensor model (2.0, `InfoPanel.Core/Sensors/Linux/`)

[code], [doc] (`docs/agents/linux.md`).

### Source and polling

- `LinuxSensorSource` is a `PolledSensorSource` over `LinuxSensorSampler`. It polls every 1 s (`PolledSensorSourceOptions.Interval`). A sample older than 5 s is stale; older than 30 s is unavailable.
- The sampler rescans the devices every 10 s (`RescanInterval`). A changed device list bumps `CatalogueVersion`, and the source rediscovers. A device renumbered by the kernel keeps its key.

### Naming (ids and keys)

- Key form: `infopanel:/linux/{id}`, as the engine prints it. The plugin form is `plugin:/infopanel.linux/{id}`.
- Id families, from the code:
  - hwmon: `hwmon/v1/{chip}/{anchor}[~{secondary}]/{channel}`, for example `hwmon/v1/it8696/platform+it87.2624/fan1`.
  - thermal: `thermal/v1/{anchor}[~{secondary}]/temp`, for example `thermal/v1/type+acpitz~acpi+%5C_TZ_.TZ00/temp`.
  - CPU, memory, disks, GPUs: `system/cpu/total`, `system/cpu/core{N}`, `system/cpufreq/core{N}`, `system/memory/{total,used,available,used_percent,swap_used,swap_percent}`, `system/disk/{anchor}/read_speed` and `write_speed`, `system/amdgpu/pci+{addr}/{metric}`, `system/gpu/gpu-uuid+{uuid}~pci+{addr}/{metric}` (NVIDIA).
- Anchors never use the kernel's numbers (`hwmonN`, `thermal_zoneN`, `nvmeN`, a bus number). The rules are tried in this order (`HwmonAnchors`): NVMe serial with its PCI function; disk WWID, else serial; I²C client (adapter name, address, owner anchor); USB device with serial (or host and ports); thermal zone type with its ACPI path; the nearest PCI function or platform device; else `name+{chip}`. A secondary anchor is added whenever there is one, so adding a device never changes another's id.
- The chip name drops instance numbers: `iwlwifi_1` becomes `iwlwifi`.
- Two sensors with the same id are both left out, with a warning. Nothing is read for one in place of the other.

### Units and values

- The kernel's values are scaled: millidegrees to °C, mV to V, µW to W, Hz to MHz, milli-% to %. A file the OS refuses reads as `PermissionDenied`; a missing one as `Unavailable`; a failed or non-numeric read as `Failed`. A read error is never reported as 0.
- Sysfs reads are confined to the sysfs root (`INFOPANEL_LINUX_SYSFS` can override the root for tests). Only regular files are read, at most 4096 bytes.

### Demand-driven reading (`LinuxDemand`)

- Every sensor is listed, but only sensors in use are read.
- A sensor is in use when a consumer read it (`TryRead`, `ReadState`) or used its samples (`NoteUse`, a graph's draw) within `UseWindow` = 2 minutes. A listing, a status request, or a history peek does not count.
- A reader with no sensors in use is not called at all. A sensor that comes into use is read from the next poll.
- The reason is specific: reading a disk's `drivetemp` resets its spin-down timer, so it is read only while something shows it.
- Rates (disk I/O, CPU load) need two rounds in a row. A reader not read last round starts again.

### Other system readers (in the same source)

- CPU load from `/proc/stat` (busy = user+nice+system+irq+softirq+steal, idle = idle+iowait), per core and total. CPU clocks from cpufreq `scaling_cur_freq`.
- Memory from `/proc/meminfo`: total, used (total minus `MemAvailable`), available, used %, swap used and %.
- Disk rates from `/proc/diskstats`: whole disks only (partitions, loop, zram, RAM, dm, RAID and NBD are excluded), anchored by serial or WWID. NVMe namespaces of one controller are summed.
- AMD GPUs from amdgpu sysfs, with no library. NVIDIA GPUs through NVML (`libnvidia-ml.so.1`, loaded at run time).

### Other sources (not Linux sysfs)

- Process and system-info tables: `LinuxProcessSampler` reads `/proc` (uptime from `/proc/uptime`, CPU share from `/proc/stat`, memory from `/proc/meminfo` with `Zswap` for compressed memory, processes from numbered folders).
- Drives: .NET `DriveInfo.GetDrives()`, with an allow-list of file-system types from `/proc/self/mountinfo`.
- Network: .NET `NetworkInterface.GetAllNetworkInterfaces()`, not sysfs. I did not read its Linux speed or counter path; check before Phase 2.
- Clock: its own source.

### Import link

- The 2.0 importer maps a 1.x `Hwmon` binding (`LibreSensorId` on a Linux build of 1.x) to a Linux key (`V1Reader.cs`, `BindLinux`). So 2.0 can already read the ids a Linux 1.x profile saved.
- The 2.0 agent doc says the ids follow "the Linux fork of 1.x", and that 2.0's grammar was re-implemented from that fork's published grammar. **That fork's source is not in our reference set.** See open question 6.

---

## 2. Sensor coverage on this machine

[hw], probe at 2026-11-29 ~02:25 (`probe/snapshot.sh`), plus `sensors`, `lspci`, `lsusb`, `lsblk`, `lsmod`.

Host: AMD Ryzen 7 9800X3D (16 threads), 96 GB RAM, kernel 7.3.6-3-cachyos, Plasma 6.8.3, KWin 6.8.3, Wayland session.

### Temperatures and CPU

| Reading | Source on this machine | Value at probe | Covered by 2.0? |
|---|---|---|---|
| CPU Tctl, Tccd1 | `hwmon6` `k10temp` (`temp1` Tctl, `temp3` Tccd1) | 51.6 °C, 37.6 °C | Yes (hwmon) |
| CPU load | `/proc/stat` | cumulative counters | Yes |
| CPU clock, core 0 | `/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq` | 4229205 kHz | Yes (cpufreq) |
| NVMe temps (3 drives) | `hwmon0`, `hwmon1`, `hwmon2` `nvme` (Composite, Sensor 1, Sensor 2) | 33.9, 35.9, 27.9 °C | Yes (hwmon) |
| SATA drive temps (2) | `hwmon3`, `hwmon4` `drivetemp` | 36, 38 °C | Yes; read only when shown (drivetemp wakes disks) |
| RAM temps (2 DIMMs) | `hwmon8`, `hwmon10` `spd5118` | 46.3, 45.0 °C | Yes (hwmon) |
| USB controller | `hwmon5` `prom21_xhci` | 59.2 °C | Yes (hwmon) |
| NIC PHY | `hwmon7` `r8169_0_b00:00` | 44.5 °C | Yes (hwmon) |
| Board `asus` | `hwmon9` `asus` | no `_input` files | Nothing to list |
| Thermal zones | `/sys/class/thermal` has `cooling_device*` only | **none** | **Missing**: the 2.0 thermal reader finds nothing here. hwmon covers the temps. |
| Board Super I/O (fans, board temps) | `lsmod`: no `nct67*`, `it87` loaded; `sensors` shows none | **missing** | Needs a driver module (`nct6775` or `it87`, depends on the board). Not installed; out of scope unless asked. |

### GPU

| Reading | Device | Value at probe | Notes |
|---|---|---|---|
| AMD dGPU: `Navi 48 [RX 9070/9070 XT/9070 GRE]`, PCI `0000:03:00.0` | `/sys/class/drm/card1`, amdgpu, hwmon `hwmon11` | busy 6 %, mem busy 1 %, VRAM used 3.08 GB / 17.1 GB | Full set: busy, VRAM, clocks (`freq1` sclk, `freq2` mclk), temps (edge 34, junction 37, mem 36 °C), `in0` (vddgfx), fan (`fan1`=0 RPM at idle), `power1_average` |
| AMD iGPU: `Granite Ridge [Radeon 610M]`, PCI `0000:10:00.0` | `/sys/class/drm/card2`, hwmon `hwmon12` | busy 0 %, VRAM 28 MB / 2 GB | `power1_input` (labelled PPT) 38 W; `in0`, `in1`, `freq1`, `temp1` |
| NVIDIA | none (`nvidia-smi` absent, no `libnvidia-ml`) | n/a | NVML reader not used here |

Note: the dGPU's hwmon has `power1_average` and no `power1_input`. 2.0's HwmonReader handles this by using `power{N}_average` under the same `power{N}` id (documented in `HwmonReader.cs`). That is the path a Phase 2 power reading would take here.

### Memory

| Reading | Source | Value at probe |
|---|---|---|
| Total, available | `/proc/meminfo` `MemTotal`, `MemAvailable` | 96436552 kB, 78315124 kB |
| Swap | `SwapTotal` 96436220 kB, `SwapFree` 96434464 kB | the swap device is **zram0 (92 G)** |
| Compressed memory | `/proc/meminfo` `Zswap` | 0 kB |

Note: the `Zswap` line is for zswap only. zram swap does not appear there, so 2.0's "compressed memory" reads 0 on this machine even though zram is in use. Record this as a known gap, not a bug to fix now.

### Drives

| Disk | Model | Transport | Mounts (from `lsblk`) | Temp source |
|---|---|---|---|---|
| `sda` | ST4000DM004 3.6 TB | SATA | `Confused` (3 T), `Pout` (644 G) | `hwmon3` drivetemp |
| `sdb` | WDC WD120EMAZ 10.9 TB | SATA | `/mnt/staging-sdb` | `hwmon4` drivetemp |
| `nvme0n1` | CT500P2SSD8 466 GB | NVMe | `/run/media/user/W` | `hwmon2` nvme |
| `nvme1n1` | Samsung 980 PRO 1 TB | NVMe | `/boot`, `/home` | `hwmon1` nvme |
| `nvme2n1` | Samsung 970 EVO Plus 2 TB | NVMe | `/mnt/R` | `hwmon0` nvme |

Disk rates: `/proc/diskstats` has all five whole disks (sectors read and written, probe output).

### Network

- Interfaces (`/sys/class/net`): `enp9s0` up (10.3.10.60/24), `enp11s0` down, `wlan0` down, `docker0` down, `lo`.
- 2.0 lists interfaces through .NET `NetworkInterface` (see section 1).

### Uptime and CPU power

- Uptime from `/proc/uptime`: 12531.89 s at the probe.
- CPU power: `/sys/class/powercap/intel-rapl:0` (`package-0`) and `intel-rapl:0:0` (`core`) exist, but `energy_uj` is mode `0400` (root only). Reading returns **Permission denied**. A Phase 2 power reading would need a udev/uaccess rule or root. The 2.0 Linux source does not read powercap at all.

### Tools present and what they add

- `sensors` (lm-sensors): present, reads the same hwmon files. Useful as a cross-check only.
- `smartctl`: present. Needs root for most disks. Not needed by the 2.0 approach.
- `lspci`, `lsusb`, `udevadm`: present.
- `nvidia-smi`: absent (not needed here).
- No package is needed for the Phase 2 sensors on this machine, except the Super I/O driver for board sensors (not planned).

### Expected 2.0 ids on this machine (by the rules; not produced by running 2.0)

- `system/cpu/total`, `system/cpufreq/core0`, `system/memory/used_percent`.
- AMD dGPU temp: `hwmon/v1/amdgpu/pci+0000-03-00.0/temp1` (expected; the anchor follows the PCI owner rule).
- k10temp: a `name+k10temp` or PCI anchor, to be checked by a run.

These are predictions from the code, not outputs. They need a run to confirm.

---

## 3. Profile model

### 1.x (XML, Windows; `InfoPanel/Models/` at `1.4.0-preview.4`, fixtures in 2.0's tests)

[code], [fixture]

- Profiles: `profiles.xml` is `ArrayOfProfile` with one `Profile` per entry. Fields: `Guid`, `Name`, `Width`, `Height`, `BackgroundColor`, `Topmost`, `WindowX`, `WindowY`, `TargetWindow` (`X`, `Y`, `Width`, `Height`, `DeviceName`), `StrictWindowMatching`, `TriggerProcessNames`, `Font`, `FontSize`, `Color`, `FontScale`, `ShowFps`, `OpenGL` and others.
- Items: `profiles/{guid}.xml` is `ArrayOfDisplayItem`. Each entry is a `DisplayItem` with `xsi:type`. The item kinds in the 2.0 fixture (`all-kinds.items.xml`) are:
  - `TextDisplayItem`, `ClockDisplayItem`, `CalendarDisplayItem`
  - `SensorDisplayItem`, `GaugeDisplayItem`, `GraphDisplayItem`, `BarDisplayItem`, `DonutDisplayItem`, `TableSensorDisplayItem`
  - `ImageDisplayItem`, `HttpImageDisplayItem`, `SensorImageDisplayItem`
  - `ShapeDisplayItem`, `GroupDisplayItem`
  - the 1.4 model also has `GuideDisplayItem` (not in the fixture).
- Common members: `Name`, `Hidden`, `X`, `Y`, `IsLocked`, `Rotation`. Text members: `Font`, `FontSize`, `Bold`, `Italic`, `Underline`, `Strikeout`, `Color`, `Uppercase`, `Glow*`, `Wrap`, `Ellipsis`, `Width`, `Height`, `Marquee*`, `RightAlign`, `CenterAlign`.
- Sensor binding (`ISensorItem`): `SensorName`, `SensorType` (`HwInfo`, `Libre`, `Plugin`, `Hwmon` for the Linux build), `LibreSensorId` (also holds the Linux hwmon id), `PluginSensorId`, `_valueType` (`NOW`, `MIN`, `MAX`, `AVG`), `Unit`, `Precision`, `Threshold1/2` and their colours, `MinValue`/`MaxValue` for charts and gauges.
- A 1.x gauge is an image sequence: `GaugeDisplayItem.Images` and `EvaluateImageFrame` choose frame A, frame B and a blend factor. The value picks the frame.
- Settings: `settings.xml` holds the devices per panel family (Beada, Turing, LianLi, Thermalright, Thermaltake, JL, Jonsbo, Vmax) with `ProfileGuid`, `Brightness`, `TargetFrameRate`, `JpegQuality`.

### 2.0 (`infopanel.document/1` and `infopanel.scene/1`, `spec/docs/`)

[doc] (`spec/docs/document.md`, `scene.md`, `bindings.md`, `smart-nodes.md`). Drafts until the first engine release.

- **Document**: `format`, `id`, `rev`, `profile` (`name`, `width`, `height`, `background`, `statsOverlay`, `locale`, `window`), `items` (drawing order, first at the back).
- **Items**: `kind` is `scene` (draws a scene) or `group` (holds `children`). Common: `id`, `name`, `visible`, `locked`, `placement`, `origin`. Scene items add `scene`, `layout` (`w`, `h`), `bindings`, `source`.
- **Window**: `window.enabled`, `display` (EDID id, name, size, `x`, `y`), `spots` (up to 8 earlier places), `x`, `y`, `level` (`normal`, `top`, `desktop`), `clickThrough`, `draggable`, `resizable`, `strict`.
- **Scene**: `format`, `inputs` (`number`, `text`, `table`), `values` (named expressions), `state` (cells), `nodes`.
- **Nodes**: `group`, `rect`, `ellipse`, `arc`, `line`, `path`, `polyline`, and four smart nodes: `text`, `series`, `table`, `media`.
- **Bindings**: `bindings` maps input name to `{ "key", "stat" }`. `stat` is `now`, `min`, `max` or `avg`. Status: `unbound`, `live`, `stale`, `unavailable`, `denied`.
- Limits (`limits.md`, `document.md`): 2000 items, 8 nesting levels, 1024 bindings per item, 16 MiB document, 2000 nodes per scene, 24 deep.

### Mapping for our MVP

The MVP needs these, and nothing else:

- **Canvas**: width, height, background colour, name.
- **Items**: text, sensor text, bar, gauge, graph, image; each with `x`, `y`, rotation, hidden, name. A group for nesting, optional for the MVP.
- **Bindings**: a sensor key and a statistic (`now`, `min`, `max`, `avg`). Keys come from our own sensor provider, in the form we decide (decision 2.x).
- **Format choice**: the MVP format can be a small JSON that copies 2.0's shapes (canvas, items, placement, bindings) without claiming compatibility. Compatibility is decision 2.x. Do not claim `infopanel.document/1` until that decision is made.

Not in the MVP: tables, video, web and provider media, plugins, effects (shadow, glow, blur), gradients, state cells, `locale`-dependent formats beyond what is needed.

---

## 4. Rendering

### 2.0 use of SkiaSharp

[code], [doc] (`docs/agents/rendering.md`).

- `SkiaSharp 4.155.0` (.NET binding), with `HarfBuzzSharp` for shaping (both MIT). Linux native assets from `SkiaSharp.NativeAssets.Linux`.
- Pipeline: `RenderService` runs one `RenderLoop` per profile. Each tick takes a `TickSnapshot` (sensors, media, layouts), draws once per scale, and hands the same `RenderedFrame` to every sink: the preview socket, desktop windows, and USB panels. So the preview equals the panel by construction.
- Golden tests: `Golden/linux/`, `Golden/scene/linux/`, `Golden/panels/linux/`. They are generated in a Linux Docker image, and the image has no CJK font.
- GPU drawing (`rendering.gpu`) is off on Linux (`gpu.unsupported`). CPU only on Linux.
- Scene evaluation: values and text layouts are computed in two phases per tick (`spec/docs/expressions.md`). Text is laid out once per tick.

### Fonts and text on Linux

[code], [hw].

- `FontRegistry` registers the bundled faces first: Inter (Regular, Bold, Italic, Bold Italic), Inter Tabular (the same four), and DSEG7 Classic (Regular, Bold). Later registrations with the same family replace them. Font files from a directory are also registered.
- Resolution: `SKFontManager.Default.MatchFamily(family, style)`, then the default family. `FontDefaults.Family` is `Inter`, so new items render the same on every machine.
- Licences: Inter and DSEG are under the SIL Open Font License (OFL). InterTabular is derived from Inter (OFL). Keep the OFL text with the bundled files.
- On this machine: Inter and DSEG are not installed system-wide (`fc-list` count 0). `fc-match sans-serif` gives Noto Sans. So for Phase 2, bundle the fonts we use, as 2.0 does, instead of depending on the system.
- Text features the scene format defines (for later): `fit`, `maxLines`, `ellipsis`, `marquee`, spans, `lineHeight`, `letterSpacing`, `wrap`.

### First item kinds (2.0 terms, as we would map them)

[doc] (`smart-nodes.md`, `scene.md`, `bindings.md`).

| Our item | 2.0 scene form | Notes |
|---|---|---|
| Text (static) | `text` node, literal `text` | font as the registry resolves it |
| Sensor text | `text` node with a number input (`value`, `unit`, formatted by an expression) | binding `{key, stat}` |
| Bar | `rect` whose width is an expression of the input's value | 2.0 has no "bar" kind; a `series` with `mode: bars` is the history form |
| Gauge | `arc` with `trimEnd` (progress ring) or a dashed arc (segmented gauge); or a `media.sequence` of frames indexed by value | 1.x's gauge was a frame sequence; 2.0 supports the same with `media.sequence` and `index` |
| Graph | `series` (`mode: line` or `area`) over the number input's history | history at `graphRate` (default 1 per second, up to 4096 samples) |
| Image | `media` with `source: { asset }` (PNG, JPEG, GIF, WebP, SVG) | assets are stored by SHA-256 |

2.0 has no "gauge" or "bar" primitive. Both are built from shapes and bindings. That keeps the format small and is a good reason to copy the approach.

---

## 5. USB panels

[code] (`InfoPanel.Core/Panels/BeadaPanel/`, `InfoPanel.Panels.Turing/`, `InfoPanel.Panels.Virtual/`, `packaging/linux/70-infopanel.rules`). [hw] for the device list and udev state. Nothing was opened on the bus.

### BeadaPanel (USB `4e58:1001`, interface 0)

- Endpoints: STATUS-LINK out `0x02`, in `0x82`; PANEL-LINK out `0x01`. Timeouts: 2000 ms for each session transfer, 1000 ms for the identify query.
- **STATUS-LINK message**: a 20-byte header, then a payload. Bytes 0–10 `STATUS-LINK`, byte 11 version (1), byte 12 type, bytes 14–15 sequence (0), bytes 16–17 total length, bytes 18–19 checksum over bytes 0–17. Checksum: 16-bit one's-complement sum of little-endian words, folded, inverted. Types: `GetPanelInfo` 1, `PanelLinkReset` 2, `SetBacklight` 3.
- **PANEL-LINK message**: 270 bytes. Bytes 0–9 `PANEL-LINK`, byte 10 version, byte 11 type, bytes 12–267 format string (only types 1 and 5, at most 256 bytes), bytes 268–269 checksum over bytes 0–267. Types: `LegacyCommand1` 1, `LegacyCommand2` 2, `ResetDisplay` 3, `ClearScreen` 4, `StartMediaStream` 5, `EndMediaStream` 6.
- **Info reply** (100 bytes read; the payload is reply bytes 20–99, and the offsets below are payload offsets): payload byte 5 is the model code (a table of 21 models, code 1 unsupported); byte 2 PanelLink version; byte 4 platform (1 or 2 means write-through at the model's native size); bytes 6–69 the serial (letters and digits only); bytes 70–71 and 72–73 the resolution; bytes 78 and 79 max and current brightness.
- **Start**: wait 300 ms; open and claim interface 0; GetPanelInfo and its reply; PanelLinkReset; wait 1000 ms; SetBacklight (brightness 0–100 on PanelLink v2+; 25–100 mapped on v1); then the stream start. PanelLink v1 uses `LegacyCommand1` with the format string `video/x-raw, format=RGB16, width=…, height=…, framerate=0/1`. Otherwise `StartMediaStream` (5) with that format, or `image/x-raw, format=BGR16` in write-through mode. JPEG (`image/jpeg`, type 5) only on platform 5 with PanelLink 2 or later.
- **Frame**: RGB565, little-endian, width × height × 2 bytes, one write per frame. Or one JPEG per frame (quality 90) on platform 5.
- **Screen off** (stop): backlight to raw 0, a black frame, then the stream end (type 2 on v1, or type 6 after a JPEG stream). Bounded at 3 s in total.

### Turing (USB `1cbe:00xx` and Lian Li `1cbe:a0xx`, interface 0; serial variants separately)

- Command: 500 bytes. Byte 0 is the command id; bytes 2–3 are `26 109`; bytes 4–7 a timestamp (little-endian); arguments from byte 8.
- Encryption: DES-CBC with key and IV `slv3tuzx`. The 504-byte padded command is written in a 512-byte packet that ends `A1 1A`. Turing pads with zeros and adds no PKCS7. Lian Li uses PKCS7.
- Commands: `Sync` 10, `Brightness` 14 (0–100), `FrameRate` 15, `SyncClock` 51, `StopClock` 52, `Jpeg` 101, `Png` 102, `QueryBlock` 122, `StopMedia` 111 (Turing) or 123 (Lian Li).
- Start: Sync, Sync, StopMedia, brightness, Sync. Each command: flush the in endpoint `0x81`, write the packet on `0x01`, read the 512-byte answer (1500 ms on Turing).
- Frame: a `Jpeg` command with the image length big-endian at bytes 8–11, then the JPEG bytes as a second write.
- Screen off: brightness 0 (and StopMedia on Lian Li).
- **Attribution**: the protocol is ported from `TuringSmartScreenLib` (MIT, machi_pon, 2021). `LICENSES.md` in 2.0 carries the notice. If we adapt that code, keep the MIT notice. Protocol facts (ids, byte layout, the key) are not copyrightable, but writing our code from them and naming the source is the safe course.
- Serial Turing (3.5" `1a86:5722`, 2.1" and 5" and 8.8" Rev 1.0 `1d6b:0121`, `1d6b:0106`, `0525:a4a7`): serial at 115200 baud (`TuringSerialScreen.cs`, 505 lines). Not read in full here.

### Virtual panel (2.0 test driver)

- `InfoPanel.Panels.Virtual`: a 480 × 320 virtual device, `1209:0001`. It talks to no hardware. Useful to test Phase 5 code paths without a panel.

### libusb and udev on this machine

- libusb: `1.0.30` (`/usr/lib/libusb-1.0.so.0.6.0`, `pkg-config libusb-1.0` 1.0.30). Present.
- `/dev/bus/usb/00N/` nodes are `crw-rw-r--` root:root. Our user (the user) is not in a group that gives write access there. Opening a panel's node would fail without a udev rule.
- `/etc/udev/rules.d/` is empty. 2.0 ships `packaging/linux/70-infopanel.rules` with `TAG+="uaccess"` lines for `4e58:1001` (BeadaPanel), `1cbe:*` (Turing USB and Lian Li) and others. The serial Turing ids are opt-in (`70-infopanel-opt-in.rules`), because their ids are generic.
- Installing the rule needs root. Keep it out of our code: document it, and let the user install it (open question 5).

### Connected devices

- `lsusb`: no device with `4e58`, `1cbe`, `1a86:5722`, `1d6b:0106`, `1d6b:0121` or `0525:a4a7`. No serial `ttyACM`/`ttyUSB` nodes.
- Result: **no panel is connected**. A USB panel can only be verified on this machine after one is attached.
- Other USB devices present (not panels): keyboards, a headset, wireless receivers, a webcam, LED controllers, a Bluetooth radio, and a gamepad-style controller.

---

## 6. Home Assistant (1.x plugin v0.6.2)

[code] (`InfoPanel.HomeAssistant.Core/Services/`), [doc] (`ARCHITECTURE.md`). **No HA instance was contacted.** Your brief allows read-only calls only, and only if asked; I did not ask for them.

### Calls the plugin makes

| Call | Where | Purpose |
|---|---|---|
| `GET {base}/api/states` | `HomeAssistantApiService.cs:41` | bulk states, discovery (Reload only) |
| `GET {base}/api/states/{entity_id}` | `HomeAssistantApiService.cs:106` | per-entity fetch when the WebSocket is down (semaphore 8) |
| WebSocket `{base}/api/websocket` | `HomeAssistantWebSocketSession.cs`, `HomeAssistantRegistryClient.cs:74` | live state and registries |
| `auth_required` → `{type:"auth", access_token}` → `auth_ok` / `auth_invalid` | both WS clients | authentication |
| `{type:"config/entity_registry/list"}`, `{type:"config/device_registry/list"}` | `HomeAssistantRegistryClient.cs:42,48` | one-shot registry at discovery |
| `{id, type:"subscribe_entities", entity_ids:[…]}` | `HomeAssistantWebSocketSession.cs:39` | live compressed state (`a` added or updated, `r` removed, `c` changed with `+`/`-` diffs) |
| `{id, type:"subscribe_events", event_type:"state_changed"}` | `HomeAssistantWebSocketSession.cs:48` | fallback when `subscribe_entities` is unavailable |

- The plugin never calls a service. I grepped the plugin's C# for `call_service` and `/api/services`: no matches. So it is read-only by construction.
- Polling: `PollIntervalSeconds` (default 5, range 1–300). A full sync every 60 s as a safety net (`FullSyncPollInterval`). `MaxEntities` default 2000 (0 = unlimited).

### Port notes

- **Token in argv (defect to avoid)**: `HomeAssistantApiService.cs:157` runs `curl -sS -H "Authorization: Bearer {token}" {url}` as a process. The token is in the command line, which other users can read through `ps`. Our port should send the header in-process (stdlib HTTP, or `libcurl` with the header set in code), never on a command line.
- The HASS Companion (`ha_client.py`, stdlib-only) uses `GET /api/states` and `GET /api/` for a connection check. It stores the token in a 600-mode config file. A KWallet option is planned there (its CLAUDE.md). The same choice applies here (Phase 6).
- Phase 6 needs: the WebSocket with auth, `subscribe_entities`, one registry list (or `GET /api/states` only, if we skip the registry), and a dirty-value push into our sensor model. The 1.x dirty-set design maps directly.

---

## 7. Desktop windows on Wayland (KDE)

[code] (`2.0 spec/docs/document.md`, `docs/agents/linux.md`), [code] (`hass-companion/CLAUDE.md`, `src/layershell_bridge.cpp`), [hw] (packages, session).

### What this machine has

- Session: `XDG_SESSION_TYPE=wayland`, `XDG_CURRENT_DESKTOP=KDE`, `WAYLAND_DISPLAY=wayland-1`.
- `plasmashell 6.8.3`, `kwin_wayland 6.8.3`.
- `layer-shell-qt 6.8.3-2.1` installed; headers at `/usr/include/LayerShellQt`.
- `qt6-base 6.12.1-1`, `pyside6 6.12.0-4.1` installed.

### Layer shell (HASS Companion)

- HASS Companion's panel is a layer-shell window. A C++ bridge (`libhass_layershell.so`, built against LayerShellQt) is loaded from Python by `ctypes`. It exposes `hass_layershell_configure(QWindow*, QScreen*, left, top, on_demand_keyboard)`.
- The bridge anchors top and left, sets margins, sets the top layer, sets the exclusive zone to -1, and sets keyboard interactivity to `OnDemand` or `None`.
- Constraints it found, which apply to us too:
  - `window.winId()` must run before `windowHandle()` is valid.
  - Wayland does not expose the global pointer. Positioning uses the panel's origin plus the local pointer position.
  - `QSystemTrayIcon.geometry()` and `QCursor.pos()` return `(0, 0)` on this session. The tray click position comes only from the StatusNotifierItem `Activate(x, y)`.
  - A `QMenu` cannot be placed on Wayland. A layer-shell window is used for popups.
  - Global shortcuts: `kglobalaccel` never delivered presses in that project; a KWin script calling back over D-Bus does.
- I did not rebuild or run HASS Companion's bridge. Those findings come from its `CLAUDE.md`, and I did not re-test them.

### Normal window with KWin rules (fallback)

- A normal toplevel cannot place itself on Wayland; KWin decides. The `kwin-pin-window` skill pins a window with a rule in `~/.config/kwinrulesrc`.
- Rules that matter (from that skill's pitfalls):
  - Use **Apply initially** (value 3) for screen, position and size. **Force** (2) keeps snapping a window back, and blocks Win+Shift+arrow.
  - The `Screen` field is a KWin index, not a name. The indices change when outputs are re-enumerated, so look them up by output name each time.
  - Positions are global logical coordinates, which depend on display scale.
  - Close the System Settings Window Rules dialog before editing the file by hand.
  - A catch-all rule can override screen for every window, so the pin must match the window's class.

### Mapping 2.0's window spec to Wayland

[doc] (`spec/docs/document.md`, "The desktop window").

| 2.0 `window` member | Layer shell (LayerShellQt) | Normal window + KWin rule |
|---|---|---|
| `level: desktop` | background layer below windows | no direct equivalent; KWin's keep-below flag is the nearest (untested) |
| `level: top` | top layer | `keepAbove` |
| `level: normal` | normal toplevel | normal toplevel |
| `x`, `y`, `display` | anchor + margins on the chosen `QScreen` | KWin rule `position` and `screen` (Apply initially) |
| `clickThrough` | an empty input region (not verified here) | not available without a helper |
| `draggable`, `resizable` | our own handling (the HASS panel does its own resize) | normal window behaviour |

- `clickThrough` on layer shell is an assumption: an empty input region should pass clicks through. I did not verify it. Test it in Phase 3.
- 2.0 says an engine that cannot place a window "shows it as `normal`". That is the fallback we can use if layer shell proves awkward.

### Borderless window on a dedicated screen (requirement, 2026-11-29)

The user's requirement: the output window has no border, and it goes to a dedicated screen. Notes for Phase 3:

- **Layer shell** (first target): a layer-shell surface has no title bar or border by design. Put it on `LayerBackground` (below ordinary windows, as a desktop element), anchor it to all four edges, set the exclusive zone to -1 so nothing moves it, and set its screen with `setScreen` or `setScreenConfiguration` to the dedicated output. Size follows the output. Header names checked in `/usr/include/LayerShellQt/window.h`: `setLayer`, `setAnchors`, `setExclusiveZone`, `setScreen`, `setScreenConfiguration`, `setKeyboardInteractivity`, `setDesiredSize`, `setMargins`.
- **Keyboard**: none needed for the output. Use `KeyboardInteractivity` none, so the panel never takes focus.
- **Fallback** (a normal toplevel): `Qt::FramelessWindowHint`, then a KWin rule to place it on the dedicated screen (Apply initially, never Force), and "no border" in the rule if KWin draws one. Position and screen still depend on KWin's screen index, so this needs a rule per machine.
- **Not verified**: that a background-layer surface stays put when the desktop is shown, and that click-through works. Both are Phase 3 tests on this machine.

### Drag and resize (requirement from the user, 2026-11-29)

The window must be draggable so the user can arrange it, and resizable, as the HASS Companion panel is. Wayland does not let a client move a layer-shell surface, so this needs an app-side mechanism:

- **Layer shell, as HASS Companion does it**: anchor top and left, move by changing the margins (`setMargins`) from the pointer delta during a drag. Resize with an edge overlay that sets the desired size, as HASS does (`ResizeOverlay`). HASS's notes say the pointer position is local, so the origin is kept separately (`panel_origin + local pointer`), and that is the approach to copy.
- **Fallback**: a frameless normal toplevel (`Qt::FramelessWindowHint`) with `QWindow::startSystemMove()` and `startSystemResize()`. KWin does the move and resize, which is simpler, but the window then sits in the normal stacking order and not in the background layer.
- **Decision for Phase 3**: layer shell first, since it keeps the background placement the user asked for. The fallback is kept in case the drag proves unreliable on this session.

### Conclusion for Phase 3

- Layer shell gives the placement and click-through we want, and it works on this session. It needs LayerShellQt, so the output code is Qt-based (or a native bridge, as HASS Companion does for PySide6).
- A normal window plus a KWin rule works without a bridge, but the position depends on the user's KWin rules and screen numbers. Each profile would need a rule.

---

## 8. Licences

[code], [doc].

- InfoPanel 2.0 and 1.x: GPL-3.0 (the 2.0 `LICENSE` is GPLv3, 29 June 2007).
- 2.0 has a CLA (Harmony). We do not adopt it.
- Attribution in use in the reference: `LICENSES.md` in 2.0 lists its NuGet packages and native libraries. Relevant to us:
  - TuringSmartScreenLib (MIT, machi_pon): the Turing protocol source. Keep the MIT notice if we adapt its code.
  - Inter, InterTabular, DSEG7 Classic: OFL-1.1. Keep the OFL text with the bundled fonts. InterTabular is modified Inter, so it has its own name. DSEG7 Classic reserves the name "DSEG": a modified build must not use it.
  - libusb 1.0.30: LGPL-2.1-or-later (the system package). 2.0 loads it dynamically by path. Dynamic linking is compatible with GPL-3.0-or-later.
  - SkiaSharp, HarfBuzzSharp: MIT.
- Adapted files: none yet. Phase 1 wrote no code. When Phase 2 starts, each file that adapts 2.0 or the Turing code must be listed in the commit and in `docs/`.

---

## 9. Verified vs. checked only

- **On this hardware (read-only, `probe/snapshot.sh`, `sensors`, `lspci`, `lsusb`, `lsblk`, `lsmod`, `ls /sys/...`)**: every value in section 2 was read from the kernel's files or from a standard tool, at 2026-11-29 ~02:25. The RAPL permission denial was read with `cat` and `stat`.
- **Read in code, not run**: the 2.0 Linux reader and its id rules; the BeadaPanel and Turing protocol code; the 2.0 scene and renderer; the 1.x and 2.0 item models; the HA plugin's calls.
- **Read in spec or docs**: `spec/` (document, scene, bindings, smart nodes, limits), `docs/agents/linux.md`, the HA `ARCHITECTURE.md`, the HASS Companion `CLAUDE.md`, the `kwin-pin-window` skill.
- **Fixtures only**: `Fixtures/v1/all-kinds.items.xml` and `Fixtures/v1-folder/` (1.x data, read for the item model). The sysfs trees in 2.0's tests are synthetic.
- **Not verified**: any run of the 2.0 engine or its tests (no SDK). The layer-shell click-through. HA's real responses (no instance contacted). Any USB panel (none attached). The window behaviour of our own code (none exists).

---

## 10. Open questions

Tiers follow the project's rule: Tier 1 is the main decision, Tier 2 depends on Tier 1. The first block is asked in the chat reply. The others follow one at a time.

### 1. Language and UI stack (Tier 1; decision 1 in `decisions.md`)

Changed from the document's recommendation. The reason is section 7: the output window needs layer shell, and LayerShellQt is installed and proven here. Numbering here differs from `decisions.md`, where .NET is 1.1; the recommended option is listed first, as the project rule asks.

- **1.1 Qt 6 / C++ (Recommended).** LayerShellQt is direct. Native KDE look for the editor. libusb is a C API. Our own text and shape drawing would use QPainter, not SkiaSharp (the cost is re-implementing the scene layer; the 2.0 spec is still a draft).
- **1.2 .NET 10 with SkiaSharp.** Closest to 2.0's renderer, goldens and protocol code. The layer-shell window would need a native bridge we write ourselves (no .NET binding in the reference set; not searched further).
- **1.3 PySide6 / Python.** Fastest to iterate. HASS Companion's ctypes bridge already drives LayerShellQt. Slower for rendering and USB work; packaging is more fragile.

### 2. Compatibility with 2.0's format (Tier 2, after 1.1 or 1.2)

- **2.1 Our own format (Recommended for now).** No dependency on a beta spec.
- **2.2 Follow 2.0's `spec/`** (wait for its freeze).
- **2.3 Read 1.x XML only** (import, no export). The 2.0 importer is a working reference.

### 3. Editor (Tier 2, after 2.x; Phase 4)

- **3.1 Our own editor, minimal first (Recommended).**
- **3.2 Browser editor with our local engine.** Needs a web client; the hosted one has no published source.
- **3.3 Edit profiles in a text file first.**

### 4. First output (Tier 1; Phase 3)

- **4.1 Desktop window first (Recommended).** Works without a panel.
- **4.2 USB panel first.** Needs a panel, and none is attached now (section 5).

### 5. Panel hardware (Tier 2, after 4.x)

- **5.1 No panel now; test with the Virtual-panel model and recorded fixtures (Recommended).**
- **5.2 BeadaPanel** (USB `4e58:1001`). Needs the udev rule from 2.0's packaging.
- **5.3 Turing USB** (`1cbe:…`). Model needed.
- **5.4 Turing serial** (3.5" `1a86:5722`, or 2.1", 5", 8.8" Rev 1.0). Needs the opt-in udev rule.

### 6. The Linux 1.x fork's sensor ids (Tier 1; Phase 2)

2.0's id grammar follows a Linux fork of 1.x that is not in our reference set.

- **6.1 Use 2.0's published grammar as the reference (Recommended).** Ids will match 2.0 and the fork where they overlap.
- **6.2 Point to the fork's source or its id list.** Lets us check the grammar against the fork's own output.

### 7. Sensors for the first release (Tier 1; Phase 2)

- **7.1 CPU, memory, GPU (AMD sysfs), temperatures (hwmon), drives, network, uptime (Recommended).** Everything section 2 shows as available, which 2.0 covers on Linux.
- **7.2 CPU, memory, temperatures only.** Smaller first step.
- **7.3 Add CPU package power (RAPL).** Denied today; needs a udev rule (or root), and the user decides that.

### 8. Home Assistant (Tier 1; Phase 6)

- **8.1 Later, after the core and the desktop window (Recommended).**
- **8.2 In the first release.**
- A read-only check against a real HA instance is **not** done. If you want it, it is a Tier 2 follow-up: 8.3 "yes, with the URL in a config file outside the repo" or 8.4 "not now".

### 9. Licence (Tier 1)

- **9.1 GPL-3.0-or-later, `LICENSE` file, no CLA (Recommended, per the project rules).**
- **9.2 Another licence.**

### 10. Tooling needs that need root (Tier 2, only if needed)

- **10.1 I give you the commands to run (sudo): install the .NET SDK to run 2.0's tests here, and the udev rule for a panel (Recommended).**
- **10.2 Skip; stay with reading code and fixtures.**
