# Tiny Space Widgets

Ultra-lightweight native **pure C + Win32** desktop customization suite for Windows 10/11.
Zero runtimes, zero Electron, zero WebView—just 9 tiny standalone executables totaling **ultra-low RAM** and **~0% idle CPU**.

![Tiny Space Widgets Preview](assets/preview.jpg)

## Project Structure
```text
tiny-space-widgets/
├── bin/                # Ready-to-run native Windows binaries (.exe)
├── src/                # Pure C + Win32 source files (.c, .h)
├── fonts/              # Bundled fonts (Space Grotesk, JetBrains Mono, Orbitron)
├── assets/             # Wallpaper & preview screenshots
├── Install.bat         # One-click install (sets wallpaper + starts + auto-start)
├── Uninstall.bat       # Stops all widgets & removes auto-start
├── launch_widgets.vbs  # Silent background launcher
└── build.bat           # Rebuild all binaries with clang
```

## Included Components
- **`tiny_widgets.exe` (`TASKS`)** — Transparent floating task list using `Space Grotesk`, crisp antialiased SDF circles, inline transparent typing (`+`), strike-out & slide-up completion animation, drag-to-reorder, resize, and **Lock Position**.
- **`tiny_pet.exe` (Robot Pet)** — 60 FPS SDF mini-robot with gravity, real throw velocity physics, cursor-tracking eyes, hover & wake-up waves, hazy pink blush toggle, 5 color themes, dangling-leg sitting, fullscreen/maximized/idle sleep, and mini fireworks celebration on task completion.
- **`tiny_stars.exe` (Twinkles & Meteors)** — Click-through twinkling stars mapped to the included space-shuttle wallpaper + diagonal shooting stars pinned behind all windows.
- **`tiny_time.exe` (Stylised Clock)** — Transparent clock with **5 styles** (**Outline Only**, **Crisp Accent**, **Minimal Solid**, **Dual-Tone**, **Tech Monospace**), **5 color themes**, resize, and **Lock Position**.
- **`tiny_cal.exe` (Calendar)** — Minimal transparent month grid with today in a centered **SDF cyan circle**, `< / >` month switching, resize, and **Lock Position**.
- **`tiny_viz.exe` (Audio Visualizer)** — Real **Windows Core Audio (`IAudioMeterInformation`)** live peak-meter equalizer with **Bottom Bars / Mirror Wave** modes and resize.
- **`tiny_metrics.exe` (System Metrics)** — Live **CPU %**, **GPU % + GPU Temp (°C)** via `nvml.dll`, and **RAM (`used/totalG  %`)** with hairline cyan progress bars and resize.
- **`tiny_caps.exe` (Caps / Num Lock Slash OSD)** — Razor-sharp diagonal slash animation in `Orbitron` with full-screen background dimming veil, angled framing brackets, kinetic rails, and sparks for **CAPS LOCK** and **NUM LOCK** ON/OFF states.
- **`tiny_saver.exe` (Meteor Pines ASCII Screensaver)** — Ultra-lightweight pure-C screensaver (**~0.16 MB RAM** when idle, 0% CPU) featuring a fine-resolution pastel Milky Way, drifting meteors, low Alpine horizon peaks, and 3-layer moonlit pine silhouettes. Automatically skips fullscreen games/videos and frees its backbuffer immediately on wake.
- **`assets/wallpaper.jpg`** — Minimalist space-shuttle wallpaper automatically applied by `Install.bat`.

## Caps / Num Lock Slash OSD Preview
![Caps Lock and Num Lock Slash OSD Preview](assets/caps_preview.png)

## Meteor Pines ASCII Screensaver Preview
![Meteor Pines ASCII Screensaver Preview](assets/saver_preview.png)

## Measured Resource & Battery Footprint
*(Measured live over a 5-second sample on Windows 11 with all 7 running)*

| Component | Working Set RAM | Private RAM | CPU (1 Core) | Threads | Handles | Binary Size |
|---|---|---|---|---|---|---|
| `tiny_widgets.exe` (`TASKS`) | `0.52 MB` | `2.17 MB` | `0.00%` | 5 | 158 | `25.5 KB` |
| `tiny_pet.exe` (Robot Pet) | `1.02 MB` | `1.98 MB` | `0.00%` | 5 | 130 | `33.0 KB` |
| `tiny_stars.exe` (Stars + Meteors) | `1.48 MB` | `1.97 MB` | `0.00%` | 5 | 130 | `18.5 KB` |
| `tiny_time.exe` (Clock) | `1.12 MB` | `2.02 MB` | `0.00%` | 5 | 131 | `19.0 KB` |
| `tiny_cal.exe` (Calendar) | `0.54 MB` | `2.02 MB` | `0.00%` | 5 | 131 | `20.5 KB` |
| `tiny_viz.exe` (Visualizer) | `1.30 MB` | `2.33 MB` | `0.00%` | 5 | 176 | `16.5 KB` |
| `tiny_metrics.exe` (System Metrics) | `1.46 MB` | `21.31 MB` | `0.00%` | 5 | 156 | `18.5 KB` |
| **Total** | **`7.44 MB`** | **`33.80 MB`** | **`0.00%`** | **35** | **1,012** | **`151.5 KB`** |

> **Battery impact:** Negligible — near-zero idle CPU, zero GPU/3D rendering, zero disk or network polling. *(Most of `tiny_metrics.exe`'s private memory is NVIDIA's `nvml.dll` driver mapping.)*

## Quick Start (One-Click Install)
1. Download or clone this repository anywhere on Windows 10/11.
2. Double-click **`Install.bat`** — sets `assets/wallpaper.jpg`, launches all 7 widgets, and enables silent auto-start at login.
3. To stop all widgets and remove auto-start, double-click **`Uninstall.bat`**.

## Build from Source
Run `build.bat` with `clang` (LLVM-MinGW).
