# Security Policy

## Supported Versions

| Version | Supported | Notes |
| :--- | :---: | :--- |
| `2.0.x` | Yes | Current native C# release (`LumaMode.exe` / `LumaMode.scr`) |
| `1.x` | No | Legacy PowerShell script (`OsdBrightnessTray.ps1`) — upgrade to `2.0.0` |

## Security & Privacy Model

- **Zero Network Footprint:** LumaMode contains no HTTP clients, sockets, telemetry, crash uploaders, or auto-updaters.
- **No Privilege Escalation:** Runs purely in standard user context (`HKCU` registry startup entry and `%LOCALAPPDATA%\LumaMode\` configuration). No kernel drivers or administrator privileges are required.
- **Minimal Attack Surface:** Compiled directly from auditable C# source in `src/` with zero third-party NuGet packages or bundled native binaries.
- **Screen-Capture Isolation:** Blackout overlays apply `WDA_EXCLUDEFROMCAPTURE` (`0x11`) so underlying desktop capture streams remain clean and unobstructed.

## Reporting a Vulnerability

If you discover a security issue, privilege concern, or crash-recovery bug, please do **not** disclose exploit details publicly before a fix is available. Report it privately by emailing **mauryakpsofficial@gmail.com** or opening a private GitHub Security Advisory on `MauryaKandula/luma-mode`.
