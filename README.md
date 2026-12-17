<div align="center">

<img src="assets/lumamode-banner.png" alt="LumaMode Hero Banner" width="100%" />

<br />

<img src="assets/lumamode-icon.png" width="112" alt="LumaMode Icon" />

# LumaMode

**Native Windows 10 / 11 HDR10, DDC/CI Brightness, 8 Viewing Modes & Stealth Blackout Controller**

[![Version](https://img.shields.io/badge/Release-v2.0.0-f5b841?style=for-the-badge&logo=github)](https://github.com/MauryaKandula/luma-mode/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-38bdf8?style=for-the-badge)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20x64-0d1017?style=for-the-badge&logo=windows)](https://github.com/MauryaKandula/luma-mode)
[![Zero Dependencies](https://img.shields.io/badge/Runtime-Zero%20External%20Deps-34d399?style=for-the-badge)](build.ps1)
[![Self-Test](https://img.shields.io/badge/Self--Test-15%2F15%20Passing-a855f7?style=for-the-badge)](src/SelfTestRunner.cs)

*One ultra-lightweight (~133 KB) native executable replacing multi-second script startup with instant `<2 ms` GPU Gamma LUT curves, dynamic CCD HDR10 control, DDC/CI hardware backlight dimming, and focus-free stealth blackout.*

</div>

---

## Live Control Center Preview

<div align="center">
  <img src="assets/flyout-preview.png" alt="LumaMode v2.0 Control Center Flyout" width="440" />
</div>

> *Rendered live with dynamic Win11 DisplayConfig CCD discovery showing detected panels, refresh rates, Master HDR10 toggle, 8 calibrated viewing modes, 5 owner-drawn dark sliders, and stealth blackout controls.*

---

## Features & Engineering Highlights

- **Zero External Dependencies (~133 KB):** Compiles directly with the built-in Windows `.NET Framework 4.x` C# compiler (`csc.exe`). No Electron, no Python runtime, no Node.js, and zero background bloat (`~15 MB` RAM, `0%` idle CPU).
- **Dynamic Multi-Monitor Discovery (CCD + DDC/CI + WMI):** Automatically discovers every attached display's friendly model name, refresh rate, HDR10 capability, `SDRWhiteLevel`, DDC/CI physical monitor handles (`dxva2.dll`), and laptop WMI backlight controls (`WmiMonitorBrightnessMethods`).
- **Coalesced Async Hardware Pipeline:** Latest-value-wins background worker queues update GDI Gamma LUT (`SetDeviceGammaRamp` with monotonic safety fallback) in `<2 ms` while smoothing DDC/CI I2C, HDR `SDRWhiteLevel`, and optional NVIDIA Digital Vibrance (`nvapi64.dll`) updates without ever stuttering the UI.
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
1. Download `LumaMode-v2.0.0-win-x64-portable.zip` (or standalone `LumaMode-v2.0.0-win-x64.exe`) from [Releases](https://github.com/MauryaKandula/luma-mode/releases).
2. Verify SHA-256 against `SHA256SUMS.txt`.
3. Run `LumaMode.exe` (or `launchers\LAUNCH_LUMAMODE.cmd`). Optionally enable **Start with Windows** in the flyout footer or tray menu.

### Build from Source (Windows 10 / 11)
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
├── AssemblyInfo.cs     # Assembly metadata & v2.0.0 versioning
├── NativeMethods.cs    # P/Invoke: Win32, CCD DisplayConfig, dxva2 DDC/CI, GDI LUT, NVAPI64
├── Models.cs           # 8 viewing presets, AppState, Blackout recovery JSON, CLI parser
├── DisplayEngine.cs    # Dynamic monitor probe, OLED LUT curve math, coalesced async workers
├── VeilWindow.cs       # Focus-free click-through capture-invisible blackout overlay
├── OsdPillForm.cs      # Focus-free floating OSD pill (WS_EX_NOACTIVATE)
├── FlyoutForm.cs       # Dark obsidian Control Center UI + custom SleekSlider + PNG preview
├── TrayApp.cs          # HotkeyHostWindow (HWND_MESSAGE), NotifyIcon, IPC, startup & lifecycle
├── SelfTestRunner.cs   # 15-check non-destructive verification suite
└── Program.cs          # CLI dispatcher, single-instance Mutex, and screensaver entrypoint
```

---

## Privacy, Security & Legal

- **100% Local & Offline:** LumaMode opens zero network sockets, makes zero external HTTP calls, and collects zero telemetry. Preferences and blackout recovery snapshots are stored locally in `%LOCALAPPDATA%\LumaMode\`.
- **License:** Released under the [MIT License](LICENSE).
- **Hardware & Safety Notice:** Please review [DISCLAIMER.md](DISCLAIMER.md) regarding DDC/CI monitor firmware behavior, HDR mode switching, Gamma LUT calibration, and power-management APIs.
- **Security Policy:** See [SECURITY.md](SECURITY.md) | **Contributing:** [CONTRIBUTING.md](CONTRIBUTING.md) | **Conduct:** [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) | **History:** [CHANGELOG.md](CHANGELOG.md).
