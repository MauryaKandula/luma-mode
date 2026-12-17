using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Management;
using System.Runtime.InteropServices;
using System.Runtime.Serialization.Json;
using System.Text;
using System.Threading;
using Microsoft.Win32;

namespace LumaMode
{
    internal sealed class DisplayEngine
    {
        private readonly string _appStatePath;
        private readonly string _blackoutStatePath;
        private readonly object _blackoutSync = new object();
        private readonly object _lutLock = new object();
        private readonly object _hwLock = new object();

        private bool _lutRunning;
        private bool _lutPending;
        private bool _lutNextHdr;
        private int _lutNextPri = -1;
        private int _lutNextSec = -1;
        private int _lutNextDepth = -1;
        private int _lutNextBlue = -1;

        private bool _hwRunning;
        private bool _hwPending;
        private bool _hwNextHdr;
        private int _hwNextPri = -1;
        private int _hwNextSec = -1;
        private int _hwNextCon = -1;
        private int _hwNextVib = -1;
        private int _hwNextDepth = -1;
        private int _hwNextBlue = -1;

        private int _lastPriBri = 68;
        private int _lastSecBri = 50;
        private int _lastBlackDepth = 12;
        private int _lastAntiBlue = 6;
        private bool? _nvApiAvailableCache;

        public DisplayEngine(string stateDirOverride)
        {
            string baseDir = stateDirOverride;
            if (string.IsNullOrEmpty(baseDir))
            {
                string localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
                baseDir = Path.Combine(localAppData, "LumaMode");
            }
            _appStatePath = Path.Combine(baseDir, "state.json");
            _blackoutStatePath = Path.Combine(baseDir, "saved_brightness.json");
        }

        public string AppStatePath
        {
            get { return _appStatePath; }
        }

        public string BlackoutStatePath
        {
            get { return _blackoutStatePath; }
        }

        private sealed class CcdPathMeta
        {
            public string FriendlyName;
            public double RefreshHz;
            public bool HdrSupported;
            public bool HdrActive;
            public uint SdrWhiteLevel;
        }

        private Dictionary<string, CcdPathMeta> QueryCcdMetadata()
        {
            Dictionary<string, CcdPathMeta> map = new Dictionary<string, CcdPathMeta>(StringComparer.OrdinalIgnoreCase);
            try
            {
                uint paths = 0;
                uint modes = 0;
                if (NativeMethods.GetDisplayConfigBufferSizes(NativeMethods.QDC_ONLY_ACTIVE_PATHS, out paths, out modes) != 0 || paths == 0)
                {
                    return map;
                }

                NativeMethods.DISPLAYCONFIG_PATH_INFO[] pathArr = new NativeMethods.DISPLAYCONFIG_PATH_INFO[paths];
                byte[] modeArr = new byte[modes * 64];
                if (NativeMethods.QueryDisplayConfig(NativeMethods.QDC_ONLY_ACTIVE_PATHS, ref paths, pathArr, ref modes, modeArr, IntPtr.Zero) != 0)
                {
                    return map;
                }

                for (int i = 0; i < (int)paths; i++)
                {
                    NativeMethods.DISPLAYCONFIG_SOURCE_DEVICE_NAME src = new NativeMethods.DISPLAYCONFIG_SOURCE_DEVICE_NAME();
                    src.header.type = 1;
                    src.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_SOURCE_DEVICE_NAME));
                    src.header.adapterId = pathArr[i].sourceInfo.adapterId;
                    src.header.id = pathArr[i].sourceInfo.id;
                    if (NativeMethods.DisplayConfigGetDeviceInfo(ref src) != 0 || string.IsNullOrEmpty(src.viewGdiDeviceName))
                    {
                        continue;
                    }

                    NativeMethods.DISPLAYCONFIG_TARGET_DEVICE_NAME tgt = new NativeMethods.DISPLAYCONFIG_TARGET_DEVICE_NAME();
                    tgt.header.type = 2;
                    tgt.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_TARGET_DEVICE_NAME));
                    tgt.header.adapterId = pathArr[i].targetInfo.adapterId;
                    tgt.header.id = pathArr[i].targetInfo.id;
                    NativeMethods.DisplayConfigGetDeviceInfo(ref tgt);

                    NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 aci = new NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2();
                    aci.header.type = 15;
                    aci.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2));
                    aci.header.adapterId = pathArr[i].targetInfo.adapterId;
                    aci.header.id = pathArr[i].targetInfo.id;
                    int aciOk = NativeMethods.DisplayConfigGetDeviceInfo(ref aci);

                    NativeMethods.DISPLAYCONFIG_SDR_WHITE_LEVEL sdr = new NativeMethods.DISPLAYCONFIG_SDR_WHITE_LEVEL();
                    sdr.header.type = 11;
                    sdr.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_SDR_WHITE_LEVEL));
                    sdr.header.adapterId = pathArr[i].targetInfo.adapterId;
                    sdr.header.id = pathArr[i].targetInfo.id;
                    int sdrOk = NativeMethods.DisplayConfigGetDeviceInfo(ref sdr);

                    CcdPathMeta meta = new CcdPathMeta();
                    meta.FriendlyName = !string.IsNullOrEmpty(tgt.monitorFriendlyDeviceName)
                        ? tgt.monitorFriendlyDeviceName.Trim()
                        : src.viewGdiDeviceName;
                    meta.RefreshHz = pathArr[i].targetInfo.refreshRate.Denominator != 0
                        ? (double)pathArr[i].targetInfo.refreshRate.Numerator / pathArr[i].targetInfo.refreshRate.Denominator
                        : 0.0;
                    if (aciOk == 0)
                    {
                        meta.HdrSupported = (aci.value & 0x10) != 0;
                        meta.HdrActive = (aci.activeColorMode == 2) || ((aci.value & 0x20) != 0);
                    }
                    meta.SdrWhiteLevel = (sdrOk == 0 && sdr.SDRWhiteLevel > 0) ? sdr.SDRWhiteLevel : 1000u;

                    if (!map.ContainsKey(src.viewGdiDeviceName))
                    {
                        map[src.viewGdiDeviceName] = meta;
                    }
                }
            }
            catch
            {
            }
            return map;
        }

        private bool IsWmiBrightnessAvailable()
        {
            try
            {
                using (ManagementObjectSearcher searcher = new ManagementObjectSearcher(@"root\wmi", "SELECT CurrentBrightness FROM WmiMonitorBrightness"))
                using (ManagementObjectCollection results = searcher.Get())
                {
                    return results.Count > 0;
                }
            }
            catch
            {
                return false;
            }
        }

        private void SetWmiBrightness(int pct)
        {
            try
            {
                byte level = (byte)(pct < 0 ? 0 : (pct > 100 ? 100 : pct));
                using (ManagementObjectSearcher searcher = new ManagementObjectSearcher(@"root\wmi", "SELECT * FROM WmiMonitorBrightnessMethods"))
                using (ManagementObjectCollection results = searcher.Get())
                {
                    foreach (ManagementObject obj in results)
                    {
                        obj.InvokeMethod("WmiSetBrightness", new object[] { (uint)1, level });
                    }
                }
            }
            catch
            {
            }
        }

        public bool IsNvApiAvailable()
        {
            if (_nvApiAvailableCache.HasValue)
            {
                return _nvApiAvailableCache.Value;
            }
            bool ok = false;
            try
            {
                IntPtr pInit = NativeMethods.NvApiQueryInterface(0x0150E828);
                if (pInit != IntPtr.Zero)
                {
                    NativeMethods.NvAPI_InitializeDel init = (NativeMethods.NvAPI_InitializeDel)Marshal.GetDelegateForFunctionPointer(
                        pInit, typeof(NativeMethods.NvAPI_InitializeDel));
                    ok = (init() == 0);
                }
            }
            catch
            {
                ok = false;
            }
            _nvApiAvailableCache = ok;
            return ok;
        }

        public List<DisplaySnapshot> ProbeDisplays()
        {
            Dictionary<string, CcdPathMeta> ccd = QueryCcdMetadata();
            bool hasWmi = IsWmiBrightnessAvailable();
            List<DisplaySnapshot> results = new List<DisplaySnapshot>();

            NativeMethods.EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero,
                delegate(IntPtr hMon, IntPtr hdc, ref NativeMethods.RECT rect, IntPtr data)
                {
                    NativeMethods.MONITORINFOEX mi = new NativeMethods.MONITORINFOEX();
                    mi.cbSize = Marshal.SizeOf(typeof(NativeMethods.MONITORINFOEX));
                    if (!NativeMethods.GetMonitorInfo(hMon, ref mi))
                    {
                        return true;
                    }

                    DisplaySnapshot snap = new DisplaySnapshot();
                    snap.DeviceName = mi.szDevice;
                    snap.IsPrimary = (mi.dwFlags & 1) != 0;
                    snap.Bounds = new Rectangle(
                        mi.rcMonitor.Left,
                        mi.rcMonitor.Top,
                        mi.rcMonitor.Right - mi.rcMonitor.Left,
                        mi.rcMonitor.Bottom - mi.rcMonitor.Top);

                    CcdPathMeta meta;
                    if (ccd.TryGetValue(mi.szDevice, out meta))
                    {
                        snap.FriendlyName = meta.FriendlyName;
                        snap.RefreshHz = meta.RefreshHz;
                        snap.HdrSupported = meta.HdrSupported;
                        snap.HdrActive = meta.HdrActive;
                        snap.SdrWhiteLevel = meta.SdrWhiteLevel;
                    }
                    else
                    {
                        snap.FriendlyName = mi.szDevice;
                        snap.SdrWhiteLevel = 1000u;
                    }

                    snap.WmiSupported = hasWmi && !snap.DdcSupported;

                    uint count = 0;
                    if (NativeMethods.GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, out count) && count > 0)
                    {
                        NativeMethods.PHYSICAL_MONITOR[] arr = new NativeMethods.PHYSICAL_MONITOR[count];
                        if (NativeMethods.GetPhysicalMonitorsFromHMONITOR(hMon, count, arr))
                        {
                            try
                            {
                                snap.PhysicalDescription = arr[0].szPhysicalMonitorDescription != null
                                    ? arr[0].szPhysicalMonitorDescription.Trim()
                                    : string.Empty;
                                snap.DdcKey = string.Format("{0}#0", mi.szDevice);
                                uint minB = 0;
                                uint curB = 0;
                                uint maxB = 0;
                                if (NativeMethods.GetMonitorBrightness(arr[0].hPhysicalMonitor, out minB, out curB, out maxB))
                                {
                                    snap.DdcSupported = true;
                                    snap.MinBrightness = minB;
                                    snap.CurrentBrightness = curB;
                                    snap.MaxBrightness = maxB;
                                }
                            }
                            finally
                            {
                                NativeMethods.DestroyPhysicalMonitors(count, arr);
                            }
                        }
                    }

                    results.Add(snap);
                    return true;
                }, IntPtr.Zero);

            // Sort primary first, then secondary
            results.Sort(delegate(DisplaySnapshot a, DisplaySnapshot b)
            {
                if (a.IsPrimary != b.IsPrimary) return a.IsPrimary ? -1 : 1;
                return string.Compare(a.DeviceName, b.DeviceName, StringComparison.OrdinalIgnoreCase);
            });

            return results;
        }

        public bool GetPrimaryHdrState()
        {
            List<DisplaySnapshot> displays = ProbeDisplays();
            for (int i = 0; i < displays.Count; i++)
            {
                if (displays[i].IsPrimary && displays[i].HdrSupported)
                {
                    return displays[i].HdrActive;
                }
            }
            for (int i = 0; i < displays.Count; i++)
            {
                if (displays[i].HdrSupported && displays[i].HdrActive)
                {
                    return true;
                }
            }
            return false;
        }

        public AppState LoadAppState(bool liveHdrFallback)
        {
            AppState loaded = ReadJsonFile<AppState>(_appStatePath);
            if (loaded != null)
            {
                loaded.Clamp();
                SeedCachedLevels(loaded);
                return loaded;
            }

            // One-time migration from legacy UltimateGamingEngine brightness_state.json
            string localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            string legacyPath = Path.Combine(Path.Combine(localAppData, "UltimateGamingEngine"), "brightness_state.json");
            LegacyBrightnessState legacy = ReadJsonFile<LegacyBrightnessState>(legacyPath);
            if (legacy != null)
            {
                AppState migrated = AppState.CreateDefault(legacy.HdrEnabled);
                migrated.UseCustomBrightness = legacy.UseCustomBrightness;
                migrated.HdrEnabled = legacy.HdrEnabled;
                migrated.ActivePresetName = !string.IsNullOrEmpty(legacy.ActivePresetName) ? legacy.ActivePresetName : migrated.ActivePresetName;
                migrated.PrimaryBrightness = legacy.PrimaryBrightness;
                migrated.SecondaryBrightness = legacy.SecondaryBrightness;
                migrated.BlackDepth = legacy.BlackDepth;
                migrated.AntiBlue = legacy.AntiBlue;
                migrated.Contrast = legacy.Contrast > 0 ? legacy.Contrast : 70;
                migrated.Vibrance = legacy.Vibrance > 0 ? legacy.Vibrance : 51;
                migrated.Clamp();
                SaveAppState(migrated);
                SeedCachedLevels(migrated);
                return migrated;
            }

            AppState fresh = AppState.CreateDefault(liveHdrFallback);
            SeedCachedLevels(fresh);
            return fresh;
        }

        private void SeedCachedLevels(AppState s)
        {
            _lastPriBri = s.PrimaryBrightness;
            _lastSecBri = s.SecondaryBrightness;
            _lastBlackDepth = s.BlackDepth;
            _lastAntiBlue = s.AntiBlue;
        }

        public void SaveAppState(AppState state)
        {
            if (state == null) return;
            state.UpdatedAt = DateTime.UtcNow.ToString("o");
            state.Clamp();
            try
            {
                WriteJsonFileAtomic(_appStatePath, state);
            }
            catch
            {
            }
        }

        // -------------------------------------------------------------------
        // OLED Anti-Blue Gamma Ramp Math (monotonic + safe)
        // -------------------------------------------------------------------
        private static void FillChannelCurve(
            ushort[] ramp, int offset, double gamma, double toeBoost, double toeSpan,
            double whitePoint, double glowLift, int zeroFloorIdx)
        {
            double relGamma = gamma / 2.20;
            for (int i = 0; i < 256; i++)
            {
                double x = i / 255.0;
                double y = Math.Pow(x, relGamma);
                if (x > 0.0 && x < toeSpan)
                {
                    double norm = x / toeSpan;
                    double w = 1.0 - (norm * norm * (3.0 - 2.0 * norm));
                    y *= (1.0 - toeBoost * w);
                }
                else if (glowLift > 0.0 && x >= toeSpan && x < 1.0)
                {
                    double h = (x - toeSpan) / (1.0 - toeSpan);
                    y += glowLift * Math.Pow(Math.Sin(Math.PI * h), 1.4);
                }
                y *= whitePoint;
                int val = (int)Math.Round(Math.Max(0.0, Math.Min(1.0, y)) * 65535.0);
                if (i <= zeroFloorIdx) val = 0;
                else if (i == 255 && whitePoint >= 0.9999) val = 65535;
                else if (i > 0 && val < ramp[offset + i - 1]) val = ramp[offset + i - 1];
                ramp[offset + i] = (ushort)val;
            }
        }

        public static ushort[] BuildOledDarkRamp(double gamma, double toeBoost, double toeSpan, double whitePoint, double glowLift)
        {
            ushort[] ramp = new ushort[256 * 3];
            FillChannelCurve(ramp, 0, gamma, toeBoost, toeSpan, whitePoint, glowLift, 0);
            FillChannelCurve(ramp, 256, gamma, toeBoost, toeSpan, whitePoint, glowLift, 0);
            FillChannelCurve(ramp, 512, gamma, toeBoost, toeSpan, whitePoint, glowLift, 0);
            return ramp;
        }

        public static ushort[] BuildOledAntiBlueRamp(int brightnessPct, int blackDepthPct, int antiBluePct)
        {
            int bri = brightnessPct < 0 ? 0 : (brightnessPct > 100 ? 100 : brightnessPct);
            int depth = blackDepthPct < 0 ? 0 : (blackDepthPct > 35 ? 35 : blackDepthPct);
            int antiBlue = antiBluePct < 0 ? 0 : (antiBluePct > 25 ? 25 : antiBluePct);

            double lutWp = 0.65 + 0.35 * (bri / 100.0);
            double baseGamma = 2.18 + (depth / 100.0) * 0.55;
            double toeRG = (depth / 100.0) * 0.65;
            double abNorm = antiBlue / 100.0;
            double span = 0.20;

            double toeG = toeRG * (1.0 + abNorm * 0.05);
            double wpG = lutWp * (1.0 - abNorm * 0.04);

            double gammaB = baseGamma + abNorm * 0.12;
            double toeB = Math.Min(0.32, toeRG * (1.0 + abNorm * 0.35) + abNorm * 0.08);
            double wpB = Math.Max(0.62, lutWp * (1.0 - abNorm * 0.22));
            int blueZeroFloor = (depth >= 14) ? 1 : 0;

            ushort[] ramp = new ushort[256 * 3];
            FillChannelCurve(ramp, 0, baseGamma, toeRG, span, lutWp, 0.0, 0);
            FillChannelCurve(ramp, 256, baseGamma, toeG, span, wpG, 0.0, 0);
            FillChannelCurve(ramp, 512, gammaB, toeB, span, wpB, 0.0, blueZeroFloor);
            return ramp;
        }

        private static bool ApplyGammaRampSafe(IntPtr dc, ushort[] desiredRamp)
        {
            if (dc == IntPtr.Zero || desiredRamp == null || desiredRamp.Length != 768) return false;
            if (NativeMethods.SetDeviceGammaRamp(dc, desiredRamp)) return true;

            ushort[] safeRef = BuildOledDarkRamp(2.20, 0.05, 0.12, 0.65, 0.0);
            double[] alphas = new double[] { 0.25, 0.50, 0.75, 1.00 };
            ushort[] trial = new ushort[768];
            for (int a = 0; a < alphas.Length; a++)
            {
                double alpha = alphas[a];
                for (int ch = 0; ch < 3; ch++)
                {
                    int off = ch * 256;
                    int zeroIdx = (ch == 2 && desiredRamp[513] == 0) ? 1 : 0;
                    for (int i = 0; i < 256; i++)
                    {
                        int v = (int)Math.Round(desiredRamp[off + i] * (1.0 - alpha) + safeRef[off + i] * alpha);
                        if (i <= zeroIdx) v = 0;
                        else if (v < trial[off + i - 1]) v = trial[off + i - 1];
                        trial[off + i] = (ushort)Math.Max(0, Math.Min(65535, v));
                    }
                }
                if (NativeMethods.SetDeviceGammaRamp(dc, trial)) return true;
            }
            return false;
        }

        // -------------------------------------------------------------------
        // Async Coalesced LUT Preview & Full Hardware Sync
        // -------------------------------------------------------------------
        public void QueueLutPreviewAsync(bool hdrActive, int priBri, int secBri, int blackDepth, int antiBlue)
        {
            lock (_lutLock)
            {
                if (priBri >= 0) _lutNextPri = priBri;
                if (secBri >= 0) _lutNextSec = secBri;
                if (blackDepth >= 0) _lutNextDepth = blackDepth;
                if (antiBlue >= 0) _lutNextBlue = antiBlue;
                _lutNextHdr = hdrActive;

                if (_lutRunning)
                {
                    _lutPending = true;
                    return;
                }
                _lutRunning = true;
                _lutPending = false;
            }

            Thread t = new Thread(delegate()
            {
                try
                {
                    while (true)
                    {
                        bool curHdr;
                        int p, s, d, b;
                        lock (_lutLock)
                        {
                            curHdr = _lutNextHdr;
                            p = _lutNextPri;
                            s = _lutNextSec;
                            d = _lutNextDepth;
                            b = _lutNextBlue;
                            _lutNextPri = -1;
                            _lutNextSec = -1;
                            _lutNextDepth = -1;
                            _lutNextBlue = -1;
                        }

                        ApplyLutCore(curHdr, p, s, d, b, false);

                        lock (_lutLock)
                        {
                            if (!_lutPending)
                            {
                                _lutRunning = false;
                                break;
                            }
                            _lutPending = false;
                        }
                    }
                }
                catch
                {
                    lock (_lutLock)
                    {
                        _lutRunning = false;
                        _lutPending = false;
                    }
                }
            });
            t.IsBackground = true;
            t.Start();
        }

        public void QueueHardwareSyncAsync(
            bool hdrActive, int priBri, int secBri, int contrast, int vibrance,
            int blackDepth, int antiBlue, bool useDdc)
        {
            lock (_hwLock)
            {
                _hwNextHdr = hdrActive;
                if (priBri >= 0) _hwNextPri = priBri;
                if (secBri >= 0) _hwNextSec = secBri;
                if (contrast >= 0) _hwNextCon = contrast;
                if (vibrance >= 0) _hwNextVib = vibrance;
                if (blackDepth >= 0) _hwNextDepth = blackDepth;
                if (antiBlue >= 0) _hwNextBlue = antiBlue;

                if (_hwRunning)
                {
                    _hwPending = true;
                    return;
                }
                _hwRunning = true;
                _hwPending = false;
            }

            Thread t = new Thread(delegate()
            {
                try
                {
                    while (true)
                    {
                        bool curHdr;
                        int p, s, c, v, d, b;
                        lock (_hwLock)
                        {
                            curHdr = _hwNextHdr;
                            p = _hwNextPri;
                            s = _hwNextSec;
                            c = _hwNextCon;
                            v = _hwNextVib;
                            d = _hwNextDepth;
                            b = _hwNextBlue;
                            _hwNextPri = -1;
                            _hwNextSec = -1;
                            _hwNextCon = -1;
                            _hwNextVib = -1;
                            _hwNextDepth = -1;
                            _hwNextBlue = -1;
                        }

                        ApplyFullHardwareCore(curHdr, p, s, c, v, d, b, useDdc);

                        lock (_hwLock)
                        {
                            if (!_hwPending)
                            {
                                _hwRunning = false;
                                break;
                            }
                            _hwPending = false;
                        }
                    }
                }
                catch
                {
                    lock (_hwLock)
                    {
                        _hwRunning = false;
                        _hwPending = false;
                    }
                }
            });
            t.IsBackground = true;
            t.Start();
        }

        private void ApplyLutCore(bool hdrActive, int priBri, int secBri, int blackDepth, int antiBlue, bool persistSdrWhite)
        {
            if (priBri >= 0) _lastPriBri = priBri;
            if (secBri >= 0) _lastSecBri = secBri;
            if (blackDepth >= 0) _lastBlackDepth = blackDepth;
            if (antiBlue >= 0) _lastAntiBlue = antiBlue;

            if (hdrActive && priBri >= 0)
            {
                SetPrimarySdrWhiteOnlyFast(priBri, persistSdrWhite);
            }

            List<DisplaySnapshot> displays = ProbeDisplays();
            bool updateAll = (blackDepth >= 0 || antiBlue >= 0);
            for (int i = 0; i < displays.Count; i++)
            {
                DisplaySnapshot disp = displays[i];
                if (!updateAll && ((disp.IsPrimary && priBri < 0) || (!disp.IsPrimary && secBri < 0)))
                {
                    continue;
                }
                int targetBri = disp.IsPrimary ? _lastPriBri : _lastSecBri;
                ushort[] ramp = BuildOledAntiBlueRamp(targetBri, _lastBlackDepth, _lastAntiBlue);
                IntPtr dc = NativeMethods.CreateDC(null, disp.DeviceName, null, IntPtr.Zero);
                if (dc != IntPtr.Zero)
                {
                    try
                    {
                        ApplyGammaRampSafe(dc, ramp);
                    }
                    finally
                    {
                        NativeMethods.DeleteDC(dc);
                    }
                }
            }
        }

        private void ApplyFullHardwareCore(
            bool hdrActive, int priBri, int secBri, int contrast, int vibrance,
            int blackDepth, int antiBlue, bool useDdc)
        {
            ApplyLutCore(hdrActive, priBri, secBri, blackDepth, antiBlue, true);

            if (vibrance >= 0 && IsNvApiAvailable())
            {
                ApplyNvApiVibrance(vibrance);
            }

            if (!useDdc)
            {
                return;
            }

            bool wmiTried = false;
            NativeMethods.EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero,
                delegate(IntPtr hMon, IntPtr hdc, ref NativeMethods.RECT rect, IntPtr data)
                {
                    NativeMethods.MONITORINFOEX mi = new NativeMethods.MONITORINFOEX();
                    mi.cbSize = Marshal.SizeOf(typeof(NativeMethods.MONITORINFOEX));
                    if (!NativeMethods.GetMonitorInfo(hMon, ref mi))
                    {
                        return true;
                    }

                    bool isPrimary = (mi.dwFlags & 1) != 0;
                    bool needPri = isPrimary && !hdrActive &&
                        ((priBri >= 0 && priBri <= 100) || (contrast >= 0 && contrast <= 100) || (antiBlue >= 0 && antiBlue <= 25));
                    bool needSec = !isPrimary && (secBri >= 0 && secBri <= 100);
                    if (!needPri && !needSec)
                    {
                        return true;
                    }

                    uint count = 0;
                    bool ddcHandled = false;
                    if (NativeMethods.GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, out count) && count > 0)
                    {
                        NativeMethods.PHYSICAL_MONITOR[] arr = new NativeMethods.PHYSICAL_MONITOR[count];
                        if (NativeMethods.GetPhysicalMonitorsFromHMONITOR(hMon, count, arr))
                        {
                            try
                            {
                                IntPtr pm = arr[0].hPhysicalMonitor;
                                if (isPrimary)
                                {
                                    if (priBri >= 0 && priBri <= 100)
                                    {
                                        ddcHandled = NativeMethods.SetMonitorBrightness(pm, (uint)priBri);
                                    }
                                    if (contrast >= 0 && contrast <= 100)
                                    {
                                        NativeMethods.SetVCPFeature(pm, NativeMethods.VCP_CONTRAST, (uint)contrast);
                                    }
                                    if (antiBlue >= 0 && antiBlue <= 25)
                                    {
                                        uint targetBlueGain = (uint)(antiBlue >= 15 ? 44 : 46);
                                        NativeMethods.SetVCPFeature(pm, NativeMethods.VCP_RED_GAIN, 50u);
                                        NativeMethods.SetVCPFeature(pm, NativeMethods.VCP_GREEN_GAIN, 49u);
                                        NativeMethods.SetVCPFeature(pm, NativeMethods.VCP_BLUE_GAIN, targetBlueGain);
                                    }
                                }
                                else
                                {
                                    ddcHandled = NativeMethods.SetMonitorBrightness(pm, (uint)secBri);
                                }
                            }
                            finally
                            {
                                NativeMethods.DestroyPhysicalMonitors(count, arr);
                            }
                        }
                    }

                    if (!ddcHandled && isPrimary && priBri >= 0 && !wmiTried)
                    {
                        wmiTried = true;
                        SetWmiBrightness(priBri);
                    }

                    return true;
                }, IntPtr.Zero);
        }

        private void SetPrimarySdrWhiteOnlyFast(int priBriPct, bool persistFinalValue)
        {
            try
            {
                uint paths = 0;
                uint modes = 0;
                if (NativeMethods.GetDisplayConfigBufferSizes(NativeMethods.QDC_ONLY_ACTIVE_PATHS, out paths, out modes) != 0 || paths == 0)
                {
                    return;
                }
                NativeMethods.DISPLAYCONFIG_PATH_INFO[] pathArr = new NativeMethods.DISPLAYCONFIG_PATH_INFO[paths];
                byte[] modeArr = new byte[modes * 64];
                if (NativeMethods.QueryDisplayConfig(NativeMethods.QDC_ONLY_ACTIVE_PATHS, ref paths, pathArr, ref modes, modeArr, IntPtr.Zero) != 0)
                {
                    return;
                }
                for (int i = 0; i < (int)paths; i++)
                {
                    NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 aci = new NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2();
                    aci.header.type = 15;
                    aci.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2));
                    aci.header.adapterId = pathArr[i].targetInfo.adapterId;
                    aci.header.id = pathArr[i].targetInfo.id;
                    if (NativeMethods.DisplayConfigGetDeviceInfo(ref aci) == 0 && (aci.value & 0x10) != 0 && aci.activeColorMode == 2)
                    {
                        int clamped = priBriPct < 0 ? 0 : (priBriPct > 100 ? 100 : priBriPct);
                        NativeMethods.DISPLAYCONFIG_SET_SDR_WHITE_LEVEL setSdr = new NativeMethods.DISPLAYCONFIG_SET_SDR_WHITE_LEVEL();
                        setSdr.header.type = -18;
                        setSdr.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_SET_SDR_WHITE_LEVEL));
                        setSdr.header.adapterId = pathArr[i].targetInfo.adapterId;
                        setSdr.header.id = pathArr[i].targetInfo.id;
                        setSdr.sdrWhiteLevel = (uint)(1000 + clamped * 22);
                        setSdr.finalValue = (byte)(persistFinalValue ? 1 : 0);
                        NativeMethods.DisplayConfigSetDeviceInfo(ref setSdr);
                        break;
                    }
                }
            }
            catch
            {
            }
        }

        public bool SetHdrAndLevelsSync(
            bool enableHdr, int priBri, int secBri, int contrast, int vibrance,
            int blackDepth, int antiBlue, bool useDdc, bool syncAutoHdr)
        {
            bool changed = false;
            try
            {
                uint paths = 0;
                uint modes = 0;
                if (NativeMethods.GetDisplayConfigBufferSizes(NativeMethods.QDC_ONLY_ACTIVE_PATHS, out paths, out modes) == 0 && paths > 0)
                {
                    NativeMethods.DISPLAYCONFIG_PATH_INFO[] pathArr = new NativeMethods.DISPLAYCONFIG_PATH_INFO[paths];
                    byte[] modeArr = new byte[modes * 64];
                    if (NativeMethods.QueryDisplayConfig(NativeMethods.QDC_ONLY_ACTIVE_PATHS, ref paths, pathArr, ref modes, modeArr, IntPtr.Zero) == 0)
                    {
                        for (int i = 0; i < (int)paths; i++)
                        {
                            NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 aci = new NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2();
                            aci.header.type = 15;
                            aci.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2));
                            aci.header.adapterId = pathArr[i].targetInfo.adapterId;
                            aci.header.id = pathArr[i].targetInfo.id;
                            if (NativeMethods.DisplayConfigGetDeviceInfo(ref aci) != 0) continue;

                            bool hdrSup = (aci.value & 0x10) != 0;
                            bool hdrUser = (aci.value & 0x20) != 0;
                            bool wcgSup = (aci.value & 0x40) != 0;
                            bool wcgUser = (aci.value & 0x80) != 0;
                            bool wcgOn = (aci.activeColorMode == 1) || (wcgSup && wcgUser);

                            if (enableHdr)
                            {
                                if (!hdrSup) continue;
                                changed = true;
                                if (aci.activeColorMode != 2 || !hdrUser)
                                {
                                    NativeMethods.DISPLAYCONFIG_SET_HDR_STATE setHdr = new NativeMethods.DISPLAYCONFIG_SET_HDR_STATE();
                                    setHdr.header.type = 16;
                                    setHdr.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_SET_HDR_STATE));
                                    setHdr.header.adapterId = pathArr[i].targetInfo.adapterId;
                                    setHdr.header.id = pathArr[i].targetInfo.id;
                                    setHdr.enableHdr = 1;
                                    NativeMethods.DisplayConfigSetDeviceInfo(ref setHdr);
                                    Thread.Sleep(550);
                                }
                                SetPrimarySdrWhiteOnlyFast(priBri, true);
                            }
                            else
                            {
                                if (hdrSup && (hdrUser || aci.activeColorMode == 2))
                                {
                                    NativeMethods.DISPLAYCONFIG_SET_HDR_STATE setHdr = new NativeMethods.DISPLAYCONFIG_SET_HDR_STATE();
                                    setHdr.header.type = 16;
                                    setHdr.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_SET_HDR_STATE));
                                    setHdr.header.adapterId = pathArr[i].targetInfo.adapterId;
                                    setHdr.header.id = pathArr[i].targetInfo.id;
                                    setHdr.enableHdr = 0;
                                    NativeMethods.DisplayConfigSetDeviceInfo(ref setHdr);
                                    Thread.Sleep(550);
                                    NativeMethods.DisplayConfigGetDeviceInfo(ref aci);
                                    wcgSup = (aci.value & 0x40) != 0;
                                    wcgUser = (aci.value & 0x80) != 0;
                                    wcgOn = (aci.activeColorMode == 1) || (wcgSup && wcgUser);
                                    changed = true;
                                }
                                if (wcgOn)
                                {
                                    NativeMethods.DISPLAYCONFIG_SET_WCG_STATE setWcg = new NativeMethods.DISPLAYCONFIG_SET_WCG_STATE();
                                    setWcg.header.type = 17;
                                    setWcg.header.size = Marshal.SizeOf(typeof(NativeMethods.DISPLAYCONFIG_SET_WCG_STATE));
                                    setWcg.header.adapterId = pathArr[i].targetInfo.adapterId;
                                    setWcg.header.id = pathArr[i].targetInfo.id;
                                    setWcg.enableWcg = 0;
                                    NativeMethods.DisplayConfigSetDeviceInfo(ref setWcg);
                                    Thread.Sleep(350);
                                    changed = true;
                                }
                            }
                        }
                    }
                }
            }
            catch
            {
            }

            if (syncAutoHdr)
            {
                SyncAutoHdrPreference(enableHdr);
            }

            ApplyFullHardwareCore(enableHdr, priBri, secBri, contrast, vibrance, blackDepth, antiBlue, useDdc);
            return changed;
        }

        private void SyncAutoHdrPreference(bool enableHdr)
        {
            try
            {
                string hdrBit = enableHdr ? "1" : "0";
                using (RegistryKey key = Registry.CurrentUser.CreateSubKey(@"Software\Microsoft\DirectX\UserGpuPreferences"))
                {
                    if (key != null)
                    {
                        key.SetValue(
                            "DirectXUserGlobalSettings",
                            string.Format("VRROptimizeEnable=1;AutoHDREnable={0};SwapEffectUpgradeEnable=1;OptimizationsForWindowedGames=1;", hdrBit),
                            RegistryValueKind.String);
                    }
                }
            }
            catch
            {
            }
        }

        private void ApplyNvApiVibrance(int targetPriVib)
        {
            try
            {
                IntPtr pInit = NativeMethods.NvApiQueryInterface(0x0150E828);
                IntPtr pEnum = NativeMethods.NvApiQueryInterface(0x9ABDD40D);
                IntPtr pGetN = NativeMethods.NvApiQueryInterface(0x22A78B05);
                IntPtr pGetDvc = NativeMethods.NvApiQueryInterface(0x0E45002D);
                IntPtr pSetDvc = NativeMethods.NvApiQueryInterface(0x4A82C2B1);
                if (pInit == IntPtr.Zero || pEnum == IntPtr.Zero || pGetN == IntPtr.Zero || pGetDvc == IntPtr.Zero || pSetDvc == IntPtr.Zero)
                {
                    return;
                }

                NativeMethods.NvAPI_InitializeDel init = (NativeMethods.NvAPI_InitializeDel)Marshal.GetDelegateForFunctionPointer(pInit, typeof(NativeMethods.NvAPI_InitializeDel));
                if (init() != 0) return;

                NativeMethods.NvAPI_EnumNvidiaDisplayHandleDel enumD = (NativeMethods.NvAPI_EnumNvidiaDisplayHandleDel)Marshal.GetDelegateForFunctionPointer(pEnum, typeof(NativeMethods.NvAPI_EnumNvidiaDisplayHandleDel));
                NativeMethods.NvAPI_GetAssociatedNvidiaDisplayNameDel getN = (NativeMethods.NvAPI_GetAssociatedNvidiaDisplayNameDel)Marshal.GetDelegateForFunctionPointer(pGetN, typeof(NativeMethods.NvAPI_GetAssociatedNvidiaDisplayNameDel));
                NativeMethods.NvAPI_GetDVCInfoExDel getDvc = (NativeMethods.NvAPI_GetDVCInfoExDel)Marshal.GetDelegateForFunctionPointer(pGetDvc, typeof(NativeMethods.NvAPI_GetDVCInfoExDel));
                NativeMethods.NvAPI_SetDVCLevelExDel setDvc = (NativeMethods.NvAPI_SetDVCLevelExDel)Marshal.GetDelegateForFunctionPointer(pSetDvc, typeof(NativeMethods.NvAPI_SetDVCLevelExDel));

                List<DisplaySnapshot> displays = ProbeDisplays();
                string primaryDevice = displays.Count > 0 ? displays[0].DeviceName : string.Empty;

                IntPtr dbuf = Marshal.AllocHGlobal(32);
                try
                {
                    for (int i = 0; i < 4; i++)
                    {
                        IntPtr hd;
                        if (enumD(i, out hd) != 0) break;
                        StringBuilder sb = new StringBuilder(64);
                        getN(hd, sb);
                        for (int k = 0; k < 32; k += 4) Marshal.WriteInt32(dbuf, k, 0);
                        Marshal.WriteInt32(dbuf, 0, (1 << 16) | 20);
                        if (getDvc(hd, 0, dbuf) == 0)
                        {
                            int curDvc = Marshal.ReadInt32(dbuf, 4);
                            int minDvc = Marshal.ReadInt32(dbuf, 8);
                            int maxDvc = Marshal.ReadInt32(dbuf, 12);
                            int defDvc = Marshal.ReadInt32(dbuf, 16);
                            bool isPrim = string.Equals(sb.ToString(), primaryDevice, StringComparison.OrdinalIgnoreCase);
                            int target = isPrim ? targetPriVib : defDvc;
                            if (curDvc != target && target >= minDvc && target <= maxDvc)
                            {
                                Marshal.WriteInt32(dbuf, 4, target);
                                setDvc(hd, 0, dbuf);
                            }
                        }
                    }
                }
                finally
                {
                    Marshal.FreeHGlobal(dbuf);
                }
            }
            catch
            {
            }
        }

        // -------------------------------------------------------------------
        // Crash-Safe Blackout Dimming & DPMS Monitor Power Control
        // -------------------------------------------------------------------
        public bool HasPendingBlackoutRecovery()
        {
            SavedBrightnessState state = LoadBlackoutStateFile();
            return state != null && state.Active && state.Monitors != null && state.Monitors.Count > 0;
        }

        public SavedBrightnessState LoadBlackoutStateFile()
        {
            return ReadJsonFile<SavedBrightnessState>(_blackoutStatePath);
        }

        public int DimAllMonitorsForBlackout(bool dryRun)
        {
            lock (_blackoutSync)
            {
                SavedBrightnessState existing = LoadBlackoutStateFile();
                if (existing == null || !existing.Active || existing.Monitors == null || existing.Monitors.Count == 0)
                {
                    SavedBrightnessState snapshot = new SavedBrightnessState();
                    snapshot.Active = true;
                    snapshot.SavedAtUtc = DateTime.UtcNow.ToString("o");
                    snapshot.Monitors = new List<SavedMonitorEntry>();

                    List<DisplaySnapshot> displays = ProbeDisplays();
                    for (int i = 0; i < displays.Count; i++)
                    {
                        DisplaySnapshot d = displays[i];
                        if (!d.DdcSupported) continue;
                        SavedMonitorEntry entry = new SavedMonitorEntry();
                        entry.Key = d.DdcKey;
                        entry.DeviceName = d.DeviceName;
                        entry.PhysicalIndex = 0;
                        entry.Description = d.PhysicalDescription;
                        entry.MinBrightness = d.MinBrightness;
                        entry.OriginalBrightness = d.CurrentBrightness;
                        entry.MaxBrightness = d.MaxBrightness;
                        snapshot.Monitors.Add(entry);
                    }

                    WriteJsonFileAtomic(_blackoutStatePath, snapshot);
                    existing = snapshot;
                }

                if (dryRun || existing.Monitors == null || existing.Monitors.Count == 0)
                {
                    return existing.Monitors != null ? existing.Monitors.Count : 0;
                }

                Dictionary<string, uint> targets = new Dictionary<string, uint>(StringComparer.OrdinalIgnoreCase);
                for (int i = 0; i < existing.Monitors.Count; i++)
                {
                    targets[existing.Monitors[i].Key] = existing.Monitors[i].MinBrightness;
                }
                return ApplyDdcBrightnessTargets(targets);
            }
        }

        public int RestoreBlackoutMonitors(bool dryRun)
        {
            lock (_blackoutSync)
            {
                SavedBrightnessState state = LoadBlackoutStateFile();
                if (state == null || state.Monitors == null || state.Monitors.Count == 0)
                {
                    DeleteFileSafe(_blackoutStatePath);
                    return 0;
                }

                int restored = 0;
                if (dryRun)
                {
                    restored = state.Monitors.Count;
                }
                else
                {
                    int woken = WakeAllMonitors();
                    if (woken > 0)
                    {
                        Thread.Sleep(250);
                    }
                    Dictionary<string, uint> targets = new Dictionary<string, uint>(StringComparer.OrdinalIgnoreCase);
                    for (int i = 0; i < state.Monitors.Count; i++)
                    {
                        SavedMonitorEntry e = state.Monitors[i];
                        uint clamped = e.OriginalBrightness;
                        if (clamped < e.MinBrightness) clamped = e.MinBrightness;
                        if (e.MaxBrightness > e.MinBrightness && clamped > e.MaxBrightness) clamped = e.MaxBrightness;
                        targets[e.Key] = clamped;
                    }
                    restored = ApplyDdcBrightnessTargets(targets);
                }

                state.Active = false;
                DeleteFileSafe(_blackoutStatePath);
                return restored;
            }
        }

        public int WakeAllMonitors()
        {
            int woken = SetMonitorsDpmPowerMode(NativeMethods.POWER_ON);
            NativeMethods.SendNotifyMessage(
                NativeMethods.HWND_BROADCAST,
                NativeMethods.WM_SYSCOMMAND,
                new IntPtr(NativeMethods.SC_MONITORPOWER),
                new IntPtr(NativeMethods.MONITOR_ON));
            return woken;
        }

        public int SetMonitorsDpmPowerMode(uint mode)
        {
            int updated = 0;
            NativeMethods.EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero,
                delegate(IntPtr hMon, IntPtr hdc, ref NativeMethods.RECT rect, IntPtr data)
                {
                    uint count = 0;
                    if (NativeMethods.GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, out count) && count > 0)
                    {
                        NativeMethods.PHYSICAL_MONITOR[] arr = new NativeMethods.PHYSICAL_MONITOR[count];
                        if (NativeMethods.GetPhysicalMonitorsFromHMONITOR(hMon, count, arr))
                        {
                            try
                            {
                                for (int i = 0; i < (int)count; i++)
                                {
                                    bool setOk = false;
                                    for (int attempt = 0; attempt < 3; attempt++)
                                    {
                                        if (NativeMethods.SetVCPFeature(arr[i].hPhysicalMonitor, NativeMethods.VCP_POWER_MODE, mode))
                                        {
                                            setOk = true;
                                            break;
                                        }
                                        Thread.Sleep(50);
                                    }
                                    if (setOk) updated++;
                                }
                            }
                            finally
                            {
                                NativeMethods.DestroyPhysicalMonitors(count, arr);
                            }
                        }
                    }
                    return true;
                }, IntPtr.Zero);
            return updated;
        }

        private int ApplyDdcBrightnessTargets(Dictionary<string, uint> keyToTarget)
        {
            int applied = 0;
            NativeMethods.EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero,
                delegate(IntPtr hMon, IntPtr hdc, ref NativeMethods.RECT rect, IntPtr data)
                {
                    NativeMethods.MONITORINFOEX mi = new NativeMethods.MONITORINFOEX();
                    mi.cbSize = Marshal.SizeOf(typeof(NativeMethods.MONITORINFOEX));
                    if (!NativeMethods.GetMonitorInfo(hMon, ref mi))
                    {
                        return true;
                    }

                    uint count = 0;
                    if (NativeMethods.GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, out count) && count > 0)
                    {
                        NativeMethods.PHYSICAL_MONITOR[] arr = new NativeMethods.PHYSICAL_MONITOR[count];
                        if (NativeMethods.GetPhysicalMonitorsFromHMONITOR(hMon, count, arr))
                        {
                            try
                            {
                                for (int i = 0; i < (int)count; i++)
                                {
                                    string key = string.Format("{0}#{1}", mi.szDevice, i);
                                    uint target;
                                    if (!keyToTarget.TryGetValue(key, out target)) continue;
                                    for (int attempt = 0; attempt < 3; attempt++)
                                    {
                                        if (NativeMethods.SetMonitorBrightness(arr[i].hPhysicalMonitor, target))
                                        {
                                            applied++;
                                            break;
                                        }
                                        Thread.Sleep(50);
                                    }
                                }
                            }
                            finally
                            {
                                NativeMethods.DestroyPhysicalMonitors(count, arr);
                            }
                        }
                    }
                    return true;
                }, IntPtr.Zero);
            return applied;
        }

        private static T ReadJsonFile<T>(string path) where T : class
        {
            try
            {
                if (!File.Exists(path)) return null;
                byte[] bytes = File.ReadAllBytes(path);
                if (bytes.Length == 0) return null;
                using (MemoryStream ms = new MemoryStream(bytes))
                {
                    DataContractJsonSerializer ser = new DataContractJsonSerializer(typeof(T));
                    return ser.ReadObject(ms) as T;
                }
            }
            catch
            {
                return null;
            }
        }

        private static void WriteJsonFileAtomic<T>(string path, T obj)
        {
            string dir = Path.GetDirectoryName(path);
            if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir))
            {
                Directory.CreateDirectory(dir);
            }
            string tmpPath = path + ".tmp." + Process.GetCurrentProcess().Id;
            using (MemoryStream ms = new MemoryStream())
            {
                DataContractJsonSerializer ser = new DataContractJsonSerializer(typeof(T));
                ser.WriteObject(ms, obj);
                File.WriteAllBytes(tmpPath, ms.ToArray());
            }
            if (File.Exists(path))
            {
                File.Replace(tmpPath, path, null);
            }
            else
            {
                File.Move(tmpPath, path);
            }
        }

        private static void DeleteFileSafe(string path)
        {
            try
            {
                if (File.Exists(path)) File.Delete(path);
            }
            catch
            {
            }
        }
    }
}
