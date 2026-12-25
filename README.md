# Tiny Space Widgets

Ultra-lightweight native **pure C + Win32** desktop customization suite for Windows 10/11.
Zero runtimes, zero Electron, zero WebView—just 3 tiny standalone executables totaling **77 KB on disk** and **~3 MB RAM**.

## Included Components
- **`tiny_widgets.exe` (`TASKS`)** — Transparent floating task list using `Space Grotesk`, crisp antialiased SDF circles, inline transparent typing (`+`), strike-out & slide-up completion animation, drag-to-reorder, resize, and **Lock Position**.
- **`tiny_pet.exe` (Robot Pet)** — 60 FPS SDF mini-robot with gravity, real throw velocity physics, cursor-tracking eyes, hover & wake-up waves, hazy pink blush toggle, 5 color themes, dangling-leg sitting, fullscreen/maximized/idle sleep, and mini fireworks celebration on task completion.
- **`tiny_stars.exe` (Twinkles & Meteors)** — Click-through twinkling stars mapped to the included space-shuttle wallpaper + diagonal shooting stars pinned behind all windows.
- **`wallpaper.jpg`** — Minimalist space-shuttle wallpaper automatically applied by `Install.bat`.

## Measured Resource & Battery Footprint
*(Measured live over a 5-second sample on Windows 11)*

| Component | Working Set RAM | Private RAM | CPU (1 Core) | Threads | Handles | Binary Size |
|---|---|---|---|---|---|---|
| `tiny_widgets.exe` (`TASKS`) | `0.51 MB` | `2.16 MB` | **`0.00%`** | 5 | 158 | `25.5 KB` |
| `tiny_pet.exe` (Robot Pet) | `1.02 MB` | `1.98 MB` | **`1.25%`** | 5 | 130 | `33.0 KB` |
| `tiny_stars.exe` (Stars + Meteors) | `1.55 MB` | `1.96 MB` | **`1.25%`** | 5 | 130 | `18.5 KB` |
| **Total** | **`3.08 MB`** | **`6.10 MB`** | **`2.50%`** | **15** | **418** | **`77.0 KB`** |

> **Battery impact:** Negligible — ~2.5% of a single CPU core (a fraction of 1% on modern multi-core laptops), zero GPU/3D rendering, and zero disk or network polling.

## Quick Start (One-Click Install)
1. Download or clone this repository anywhere on Windows 10/11.
2. Double-click **`Install.bat`** — it automatically:
   - Sets **`wallpaper.jpg`** as your desktop wallpaper.
   - Launches all 3 widgets immediately.
   - Creates a `TinyWidgets.lnk` Startup shortcut so everything auto-starts silently on login.
3. To stop all widgets and remove auto-start, double-click **`Uninstall.bat`**.

## Controls
- **`TASKS`:** Click `+` to add inline (`Enter` to save, `Esc` to cancel), click circle to complete (triggers robot fireworks!), drag text to reorder, drag header to move, right-click for **Size**, **Lock Position**, and **Toggle Robot / Stars**.
- **Robot Pet:** Drag & fling to throw, double-click to pet, right-click for **Sleep / Wake**, **Size**, **Blush Cheeks**, and **Color Theme**.

## Build from Source
Run `build.bat` with `clang` (LLVM-MinGW) or `gcc` (MinGW).
