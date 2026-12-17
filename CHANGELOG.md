# Changelog

All notable changes to **LumaMode** are documented in this file.

## [2.0.0] - 2026-12-17

### Added
- **Unified Native C# Architecture (`LumaMode.exe` + `LumaMode.scr`):** Rebuilt from the ground up into a ~133 KB zero-dependency Windows 10/11 executable with Per-Monitor V2 DPI awareness.
- **Dynamic Display Discovery:** Uses Windows DisplayConfig CCD (`QueryDisplayConfig`) to detect friendly monitor names, refresh rates, HDR10 support, and `SDRWhiteLevel`, paired with DDC/CI (`dxva2.dll`) and WMI (`WmiMonitorBrightnessMethods`) laptop fallback.
- **Modern Dark Obsidian Control Center (`FlyoutForm`):** Master HDR10 toggle, 4×2 grid for all 8 Viewing Modes, 5 owner-drawn `SleekSlider` controls, stealth blackout/monitors-off bar, startup toggle, and `--render-preview` offscreen capture.
- **Stealth Blackout & Hardware DPM Off (`NightVeil` Engine):** Per-monitor pure-black click-through capture-invisible (`WDA_EXCLUDEFROMCAPTURE = 0x11`) overlays, `SetThreadExecutionState` keep-awake, crash-safe DDC/CI brightness snapshots (`saved_brightness.json`), and `--monitors-off` (`0xD6 = 4` + `SC_MONITORPOWER = 2`).
- **Automated Verification (`--self-test`) & Windows CI:** 15-check non-destructive self-test suite and GitHub Actions build workflow.

### Fixed
- **Focus-Stealing OSD:** Replaced standard focus-grabbing forms with `WS_EX_NOACTIVATE | WS_EX_TRANSPARENT` `OsdPillForm` (`ShowWithoutActivation = true`).
- **Startup Latency & Reliability:** Eliminated ~2–3 second runtime PowerShell `Add-Type` compilation and unsafe `OpenInputDesktop`/`SetThreadDesktop` calls; added `MOD_NOREPEAT` for HDR/Mode toggles and idempotent `ApplicationContext.Dispose` teardown.
- **Backward Compatibility:** Preserved migration from legacy `%LOCALAPPDATA%\UltimateGamingEngine\brightness_state.json` and `Global\UltimateGamingOsdBrightnessShow` IPC.

## [1.0.0] - 2026-11-24

### Initial Release
- PowerShell-based system tray brightness & 8-mode controller (`OsdBrightnessTray.ps1` + `Apply-DisplayCalibration.ps1`) with DDC/CI, OLED gamma LUT curves, NVAPI Digital Vibrance, and HDR10 toggle.
