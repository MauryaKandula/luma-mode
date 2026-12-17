# Contributing to LumaMode

Thank you for contributing to **LumaMode**!

## Development Requirements

- Windows 10 or Windows 11 (x64)
- Built-in `.NET Framework 4.x` C# compiler (`C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe`) — **no Visual Studio or NuGet required**
- **C# 5 Compatibility:** All files under `src/` must compile cleanly under `csc.exe` v4.0.30319 (C# 5). Avoid C# 6+ syntax (`$""`, `?.`, `out var`, `nameof`, `=>` members).

## Build & Verify Locally

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
.\dist\LumaMode.exe --self-test
```

Ensure `--self-test` prints `"all_passed": true` with exit code `0`.

## Pull Request Checklist

1. Keep changes minimal, modular, and strictly C# 5 compatible.
2. Preserve non-destructive `--self-test` behavior (never mutate live monitor brightness or user config during tests).
3. Verify `build.ps1` produces both `LumaMode.exe` and `LumaMode.scr` with zero compiler warnings.
4. Update `README.md` or `CHANGELOG.md` if adding CLI flags, hotkeys, or modes.
