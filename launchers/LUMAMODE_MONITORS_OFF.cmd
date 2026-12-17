@echo off
if exist "%~dp0..\LumaMode.exe" (
    "%~dp0..\LumaMode.exe" --monitors-off
) else (
    "%~dp0..\dist\LumaMode.exe" --monitors-off
)
