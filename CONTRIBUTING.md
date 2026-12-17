# Contributing to LumaMode

Thank you for contributing to **LumaMode**!

## Development Requirements

- Windows 10 or Windows 11 (x64)
- Visual Studio 2022 / Build Tools with **MSVC v143 C++ x64/x86 build tools** and **Windows 10/11 SDK** (`cl.exe`, `rc.exe`, `link.exe`, `vswhere.exe`)

## Build & Verify Locally

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
.\dist\LumaMode.exe --self-test
```

Ensure `--self-test` prints `"all_passed": true` across all 16 checks (including `"low_memory_ok": true`) with exit code `0`.

## Pull Request Checklist

1. Keep code pure Win32 C++17 with zero external third-party runtime dependencies or heavy frameworks.
2. Destroy lazy UI windows (`Flyout`, `OSD`, `Veil`) on hide/close and call `TrimProcessMemory()` to keep idle RAM minimal.
3. Preserve non-destructive `--self-test` behavior (never mutate live monitor brightness or user config during tests).
4. Verify `build.ps1` produces both `LumaMode.exe` and `LumaMode.scr` with zero compiler warnings.
