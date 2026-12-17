# Hardware & Software Disclaimer

**LumaMode** interacts directly with Windows display subsystems and monitor control interfaces, including:

1. **DDC/CI (`dxva2.dll`):** Reads and writes monitor VCP brightness (`0x10`), contrast (`0x12`), RGB gains (`0x16`–`0x1A`), and power mode (`0xD6`). Monitor firmware varies across manufacturers; some displays ignore certain VCP codes, lock VCP controls while HDR10 is active, or require a brief wake signal (`--restore` or monitor power button) after entering DPM standby (`0xD6 = 4`).
2. **Windows DisplayConfig (CCD) HDR/WCG & `SDRWhiteLevel`:** Toggling Windows HDR10 or WCG (`DisplayConfigSetDeviceInfo`) triggers a brief driver mode handshake managed by Windows and your GPU driver.
3. **GDI Gamma Ramps (`SetDeviceGammaRamp`) & NVIDIA NVAPI (`nvapi64.dll`):** Software OLED shadow-toe / anti-blue gamma curves are clamped monotonically for safety (`ApplyGammaRampSafe`). NVAPI Digital Vibrance is invoked dynamically only when an NVIDIA driver is present and is skipped gracefully on AMD/Intel GPUs.
4. **Power Management (`SetThreadExecutionState` & `SC_MONITORPOWER`):** Stealth Blackout keeps the system awake (`ES_SYSTEM_REQUIRED`) while darkening or powering down displays. Ensure adequate chassis ventilation when running unattended overnight workloads.

## No Telemetry & Zero Warranty

- LumaMode operates **100% locally** with zero network connections, analytics, or telemetry. All settings remain strictly on your device under `%LOCALAPPDATA%\LumaMode\`.
- This software is provided **"AS IS"**, without warranty of any kind, express or implied, in accordance with the [MIT License](LICENSE). Use of hardware display control commands is at your own discretion and responsibility.
