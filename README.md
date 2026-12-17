<div align="center">

<img src="assets/lumamode-banner.png" alt="LumaMode Hero Banner" width="100%" />

<br />

<img src="assets/lumamode-icon.png" width="112" alt="LumaMode Icon" />

# LumaMode

**Native Windows 10 / 11 HDR10, DDC/CI Brightness, 8 Viewing Modes & Stealth Blackout Controller**

[![Version](https://img.shields.io/badge/Release-v2.1.0-f5b841?style=for-the-badge&logo=github)](https://github.com/MauryaKandula/luma-mode/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-38bdf8?style=for-the-badge)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20x64-0d1017?style=for-the-badge&logo=windows)](https://github.com/MauryaKandula/luma-mode)
[![Zero Dependencies](https://img.shields.io/badge/Runtime-Pure%20Win32%20C%2B%2B17-34d399?style=for-the-badge)](build.ps1)
[![Self-Test](https://img.shields.io/badge/Self--Test-16%2F16%20Passing-a855f7?style=for-the-badge)](src/TrayAndMain.cpp)

*Pure native Win32 C++17 (`~334 KB` binary, **~188 KB–1.7 MB idle RAM**, `0%` idle CPU) living quietly inside the Windows 11 `^` tray overflow — zero taskbar clutter, instant `<2 ms` GPU Gamma LUT curves, dynamic CCD HDR10 control, DDC/CI hardware dimming, and focus-free stealth blackout.*

</div>

---

## Live Control Center Preview

<div align="center">
  <img src="assets/flyout-preview.png" alt="LumaMode v2.1 Control Center Flyout" width="440" />
</div>

> *Rendered live with dynamic Win11 DisplayConfig CCD discovery showing detected panels, refresh rates, Master HDR10 toggle, 8 calibrated viewing modes, 5 owner-drawn dark sliders, and stealth blackout controls.*

---

## Features & Engineering Highlights

- **Pure Native Win32 C++17 Zero-RAM Footprint:** Statically compiled MSVC x64 executable (`~334 KB`) with zero external runtimes (no .NET CLR, no Electron, no Python, no Node.js). Lazy GDI UI windows (`Flyout`, `OSD`, `Veil`) are destroyed on close and working-set trimmed (`EmptyWorkingSet`), keeping idle tray memory at **`~188 KB–1.7 MB`** with `0%` idle CPU.
- **Resilient Windows 11 `^` Tray Overflow Integration:** Hidden `0×0` unshown sink (`WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`) stays 100% hidden from the taskbar and `Alt+Tab`, retries `Shell_NotifyIconW` on early boot, automatically restores on `TaskbarCreated` Explorer restarts, and keeps `IsPromoted = 0` so the icon lives neatly inside the `^` arrow tray overflow.
- **Dynamic Multi-Monitor Discovery (CCD + DDC/CI):** Automatically discovers every attached display's friendly model name, refresh rate, HDR10 capability, `SDRWhiteLevel`, and DDC/CI physical monitor handles (`dxva2.dll`).
- **On-Demand Coalesced Async Pipeline:** Short-lived `64 KB`-stack worker coalesces instant `<2 ms` GDI Gamma LUT (`SetDeviceGammaRamp` with monotonic safety fallback), DDC/CI I2C, HDR `SDRWhiteLevel`, and optional NVIDIA Digital Vibrance (`nvapi64.dll`), then exits so zero idle worker threads remain.
- **Non-Activating OSD & Stealth Blackout (`NightVeil` Engine):**
  - **Floating OSD Pill:** Uses `WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOPMOST` so `Ctrl+Alt+Up/Down` brightness adjustments never alt-tab or steal focus from fullscreen games.
  - **Stealth Blackout (`Ctrl+Alt+B`):** Covers every monitor in pure `#000000` (`WDA_EXCLUDEFROMCAPTURE = 0x11` so screen sharing/capture tools remain unobstructed), dims hardware backlights to `0%`, and enforces keep-awake (`SetThreadExecutionState`).
  - **Crash-Safe Hardware Recovery (`--monitors-off` / `--restore`):** Atomically snapshots each monitor's original brightness keyed by `<DeviceName>#<PhysicalIndex>` before dimming or issuing DDC/CI DPM Off (`0xD6 = 4`) + Windows DPMS standby (`SC_MONITORPOWER = 2`), guaranteeing accurate restoration on wake, exit, or logoff.
- **Native Windows Screen Saver (`.scr`):** Identical signed-free portable binary works as `LumaMode.scr` (`/s`, `/c`, `/p <hwnd>`).

---

## 8 Calibrated Viewing Modes

| # | Preset ID | Display Mode | Primary / Secondary | Black Depth | Anti-Blue Warmth | Contrast / Vibrance |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: |
| **1** | `HDR_CINEMA` | **HDR10 ON** | `68%` / `50%` | `12%` | `6%` | `70%` / `51%` |
| **2** | `HDR_VIVID` | **HDR10 ON** | `82%` / `55%` | `14%` | `5%` | `72%` / `53%` |
| **3** | `HDR_DARK` | **HDR10 ON** | `38%` / `28%` | `16%` | `10%` | `68%` / `50%` |
| **4** | `4K_RAW` | **Pure SDR** | `75%` / `52%` | `8%` | `5%` | `70%` / `50%` |
| **5** | `OLED_NATURAL` | **Pure SDR** | `68%` / `48%` | `16%` | `7%` | `71%` / `50%` |
| **6** | `COMFORT_DAILY` | **Pure SDR** | `56%` / `42%` | `6%` | `10%` | `69%` / `50%` |
| **7** | `EYECARE_WARM` | **Pure SDR** | `42%` / `32%` | `5%` | `18%` | `67%` / `50%` |
| **8** | `MIDNIGHT_DARK` | **Pure SDR** | `24%` / `18%` | `14%` | `12%` | `66%` / `50%` |

---

## Global Hotkeys

| Shortcut | Action |
| :--- | :--- |
| `Ctrl + Alt + L` | Open / hide **LumaMode Control Center** near system tray |
| `Ctrl + Alt + M` | Cycle through all **8 Viewing Modes** with focus-free OSD pill |
| `Ctrl + Alt + H` | Toggle **Master HDR10 + Auto-Game HDR** (`ON` / `OFF`) |
| `Ctrl + Alt + Up` / `Down` | Adjust brightness in `±5%` steps (key-repeat supported) |
| `Ctrl + Alt + B` | Toggle **Stealth Blackout** (`#000000` click-through veil + `0%` backlight) |
| `Ctrl + Alt + O` | Power down panels (**Monitors Off** via DDC/CI DPM + DPMS) while PC stays awake |
| `Ctrl + Alt + Q` | Exit LumaMode cleanly & restore saved monitor brightness |

---

## CLI & Screensaver Usage

```powershell
# Open Control Center flyout (default)
LumaMode.exe --flyout

# Start quietly in System Tray
LumaMode.exe --tray

# Apply a viewing mode or brightness directly from scripts
LumaMode.exe --mode EYECARE_WARM
LumaMode.exe --hdr off --brightness 45

# Stealth blackout / one-shot monitors off / restore
LumaMode.exe --blackout
LumaMode.exe --monitors-off
LumaMode.exe --restore

# Diagnostics & non-destructive automated verification
LumaMode.exe --status
LumaMode.exe --self-test
```

Windows Screen Saver modes supported by `LumaMode.scr`: `/s` (blackout), `/c` (settings & monitor diagnostics), `/p <hwnd>` (preview).

---

## Installation & Building from Source

### Portable Release
1. Download `LumaMode-v2.1.0-win-x64-portable.zip` (or standalone `LumaMode-v2.1.0-win-x64.exe`) from [Releases](https://github.com/MauryaKandula/luma-mode/releases).
2. Verify SHA-256 against `SHA256SUMS.txt`.
3. Run `LumaMode.exe --tray` (to start quietly in the `^` tray overflow) or `launchers\LAUNCH_LUMAMODE.cmd`. Optionally enable **Start with Windows** in the flyout footer or tray menu.

### Build from Source (Windows 10 / 11 + MSVC Build Tools)
```powershell
git clone https://github.com/MauryaKandula/luma-mode.git
cd luma-mode
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
.\dist\LumaMode.exe --self-test
```

---

## Architecture

```text
src/
├── resource.h          # Embedded icon & version resource IDs
├── LumaMode.rc         # Multi-res icon & Win32 version info resource script
├── LumaMode.h          # Shared structs, 8 modes, CCD definitions & TrimProcessMemory
├── DisplayEngine.cpp   # Dynamic CCD + DDC/CI probe, OLED LUT, on-demand 64KB worker, JSON
├── UiWindows.cpp       # Lazy pure-GDI Flyout, non-activating OSD pill, Veil & offscreen PNG
└── TrayAndMain.cpp     # Hidden TaskbarCreated sink, ^ overflow tray, IPC, 16-check self-test
```

---

## Privacy, Security & Legal

- **100% Local & Offline:** LumaMode opens zero network sockets, makes zero external HTTP calls, and collects zero telemetry. Preferences and blackout recovery snapshots are stored locally in `%LOCALAPPDATA%\LumaMode\`.
- **License:** Released under the [MIT License](LICENSE).
- **Hardware & Safety Notice:** Please review [DISCLAIMER.md](DISCLAIMER.md) regarding DDC/CI monitor firmware behavior, HDR mode switching, Gamma LUT calibration, and power-management APIs.
- **Security Policy:** See [SECURITY.md](SECURITY.md) | **Contributing:** [CONTRIBUTING.md](CONTRIBUTING.md) | **Conduct:** [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) | **History:** [CHANGELOG.md](CHANGELOG.md).
