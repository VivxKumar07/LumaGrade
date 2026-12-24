<div align="center">
  <img src="assets/lumagrade_logo.png" alt="LumaGrade Logo" width="84" height="84" />
  <h1>LumaGrade</h1>
  <p><strong>Lightweight native Windows app for software display brightness &amp; adaptive color grading.</strong></p>
  <p>Make dim displays clearer and richer for movies, TV shows, and night viewing — without pushing hardware backlight limits or washing out blacks.</p>

  <p>
    <a href="https://github.com/VivxKumar07/LumaGrade/releases/latest">
      <img src="https://img.shields.io/github/v/release/VivxKumar07/LumaGrade?style=flat-square&color=f2f3f5&labelColor=1b1c20" alt="Latest Release" />
    </a>
    <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-2d2e34?style=flat-square&labelColor=1b1c20" alt="Windows 10/11" />
    <img src="https://img.shields.io/badge/built%20with-C%2B%2B%20%2F%20Win32%20GDI%2B-2d2e34?style=flat-square&labelColor=1b1c20" alt="C++ Win32 GDI+" />
    <img src="https://img.shields.io/badge/size-~290%20KB-2d2e34?style=flat-square&labelColor=1b1c20" alt="290 KB" />
    <a href="LICENSE">
      <img src="https://img.shields.io/badge/license-MIT-2d2e34?style=flat-square&labelColor=1b1c20" alt="MIT License" />
    </a>
  </p>

  <p>
    <a href="https://github.com/VivxKumar07/LumaGrade/releases/download/v1.0.0/LumaGrade-Setup.msi"><strong>Download Installer (MSI)</strong></a>
    &nbsp;·&nbsp;
    <a href="https://github.com/VivxKumar07/LumaGrade/releases/download/v1.0.0/LumaGrade.exe">Download Portable EXE</a>
  </p>
</div>

---

## Why LumaGrade?

Many laptops and budget monitors feel too dim for movies, dark scenes, or evening viewing — even at 100% hardware brightness. Simply cranking gamma in Windows calibration often leaves the screen looking **milky, foggy, or whitish**.

**LumaGrade** solves this at the GPU gamma-ramp level in pure native C++ (**~290 KB, instant launch, minimal RAM**):
- **Black-anchored LUT curves** keep true blacks at `0.0` so dark scenes stay deep and crisp with zero whitish washout.
- **Real-time scene adaptation** smoothly adjusts midtone brightness, gamma, contrast, and subtle color balance as scenes change.
- **Safe & reversible** — click **Reset** or press `Ctrl+Alt+R` anytime to restore your linear display profile immediately.

---

## Features

- **One-Click Auto Optimize** — samples what's currently on screen and sets balanced brightness, gamma, and contrast instantly.
- **6 Real-Time Color Grading Sliders** (click any label pill to reset just that slider):
  - **Brightness** (`70% – 135%`) — highlight-safe midtone boost
  - **Gamma** (`0.55 – 1.40`) — smooth shadow/midtone recovery
  - **Shadow Lift** (`0% – 18%`, default `0%`) — subtle dark-scene detail recovery
  - **Contrast** (`-20% – +50%`) — S-curve richness that preserves deep blacks
  - **Warmth** (`-30C – +30W`) — cool to warm color temperature tuning
  - **Auto Adapt** (`0% – 100%`) — control how strongly scenes auto-adjust
- **5 Built-In Presets:** `Auto`, `Cinema`, `Vivid`, `Night`, and `Natural`.
- **Multi-Monitor Support** — apply to **All Displays** or target a specific monitor.
- **System Tray Support** — closing the window hides to the notification area with quick tray controls (`Open`, `Auto Optimize`, `Pause/Resume`, `Reset Display`, `Launch on Startup`, `Quit`).
- **Launch on Startup** — optional Windows startup toggle (`--tray` starts silently in the system tray).
- **Native Dark UI** — crisp Win32 GDI+ double-buffered interface with Windows 11 dark titlebar and rounded corners.
- **Tiny & Fast** — ~290 KB standalone `.exe`, zero runtime dependencies, zero telemetry, 100% offline.

---

## Global Hotkeys

| Shortcut | Action |
| :--- | :--- |
| `Ctrl + Alt + B` | Toggle LumaGrade On / Off |
| `Ctrl + Alt + ↑` | Increase software brightness |
| `Ctrl + Alt + ↓` | Decrease software brightness |
| `Ctrl + Alt + R` | Reset display back to normal |

---

## Installation

### Option 1 — Setup Wizard (Recommended)
1. Download **`LumaGrade-Setup.msi`** from the [v1.0.0 Release](https://github.com/VivxKumar07/LumaGrade/releases/tag/v1.0.0).
2. Run the installer (per-user install, no admin prompt required).
3. Launch **LumaGrade** from the Start Menu or Desktop shortcut.

### Option 2 — Portable
1. Download **`LumaGrade.exe`** from the [v1.0.0 Release](https://github.com/VivxKumar07/LumaGrade/releases/tag/v1.0.0).
2. Put it in any folder and run it — settings save automatically to `LumaGrade.ini` right next to the executable.

---

## Building from Source

### Requirements
- Windows 10 or Windows 11 (x64)
- Visual Studio with **Desktop development with C++** (MSVC)
- *(Optional, for MSI)* [WiX Toolset v7](https://wixtoolset.org/) with `WixToolset.UI.wixext`

### Build the EXE
```bat
cd src
build_native.bat
```
Output: `src\LumaGrade.exe`

### Build the MSI Installer
```bat
cd installer
wix build LumaGrade.wxs -ext WixToolset.UI.wixext -o LumaGrade-Setup.msi
```

---

## Notes & Compatibility
- Works with SDR desktops, movies, VLC, MPC-HC, and standard browser video playback.
- Some DRM-protected or HDR hardware-overlay video streams may bypass Windows GDI gamma ramps; LumaGrade detects pure-black/protected frames and holds steady instead of flickering.
- Quitting via the tray menu (**Quit**) or clicking **Reset** immediately restores your monitor to a clean linear identity gamma ramp.

---

## License

Released under the [MIT License](LICENSE).
