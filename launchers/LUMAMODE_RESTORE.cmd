@echo off
if exist "%~dp0..\LumaMode.exe" (
    "%~dp0..\LumaMode.exe" --restore
) else (
    "%~dp0..\dist\LumaMode.exe" --restore
)
