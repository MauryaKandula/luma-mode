@echo off
if exist "%~dp0..\LumaMode.exe" (
    start "" "%~dp0..\LumaMode.exe" --blackout
) else (
    start "" "%~dp0..\dist\LumaMode.exe" --blackout
)
