using System;
using System.Collections.Generic;
using System.Drawing;
using System.Runtime.Serialization;

namespace LumaMode
{
    internal static class IpcNames
    {
        public const string MutexName = @"Local\LumaMode_SingleInstance_v2";
        public const string FlyoutEventName = @"Local\LumaMode_FlyoutEvent_v2";
        public const string ToggleBlackoutEventName = @"Local\LumaMode_ToggleBlackoutEvent_v2";
        public const string BlackoutOnEventName = @"Local\LumaMode_BlackoutOnEvent_v2";
        public const string DpmsOffEventName = @"Local\LumaMode_DpmsOffEvent_v2";
        public const string ExitRestoreEventName = @"Local\LumaMode_ExitRestoreEvent_v2";
        public const string LegacyShowEventName = @"Global\UltimateGamingOsdBrightnessShow";
    }

    internal sealed class ViewingModePreset
    {
        public string Id;
        public string Name;
        public string ShortLine1;
        public string ShortLine2;
        public bool Hdr;
        public int PriBri;
        public int SecBri;
        public int BlackDepth;
        public int AntiBlue;
        public int Contrast;
        public int Vibrance;
        public string MenuText;

        public ViewingModePreset(
            string id, string name, string line1, string line2,
            bool hdr, int pri, int sec, int depth, int blue, int con, int vib, string menuText)
        {
            Id = id;
            Name = name;
            ShortLine1 = line1;
            ShortLine2 = line2;
            Hdr = hdr;
            PriBri = pri;
            SecBri = sec;
            BlackDepth = depth;
            AntiBlue = blue;
            Contrast = con;
            Vibrance = vib;
            MenuText = menuText;
        }

        public static readonly ViewingModePreset[] All = new ViewingModePreset[]
        {
            new ViewingModePreset("HDR_CINEMA",    "HDR Cinema / Game", "1. HDR Cinema",  "/ Game",    true,  68, 50, 12,  6, 70, 51, "1. HDR Cinema / Game (HDR ON | 68% | Depth 12%)"),
            new ViewingModePreset("HDR_VIVID",     "HDR Vivid Peak",    "2. HDR Vivid",   "Peak",      true,  82, 55, 14,  5, 72, 53, "2. HDR Vivid Peak (HDR ON | 82% | Pop 53%)"),
            new ViewingModePreset("HDR_DARK",      "HDR Dark Room",     "3. HDR Dark",    "Room",      true,  38, 28, 16, 10, 68, 50, "3. HDR Dark Room (HDR ON | 38% | Depth 16%)"),
            new ViewingModePreset("4K_RAW",        "4K Raw SDR",        "4. 4K Raw",      "SDR",       false, 75, 52,  8,  5, 70, 50, "4. 4K Raw SDR (HDR OFF | 75% | Raw 50%)"),
            new ViewingModePreset("OLED_NATURAL",  "Natural OLED SDR",  "5. Natural OLED","SDR",       false, 68, 48, 16,  7, 71, 50, "5. Natural OLED SDR (HDR OFF | 68% | Depth 16%)"),
            new ViewingModePreset("COMFORT_DAILY", "Daily Comfort SDR", "6. Daily Comfort","SDR",      false, 56, 42,  6, 10, 69, 50, "6. Daily Comfort SDR (HDR OFF | 56% | Warm 10%)"),
            new ViewingModePreset("EYECARE_WARM",  "Eye Care Warm SDR", "7. Eye Care Warm","SDR",      false, 42, 32,  5, 18, 67, 50, "7. Eye Care Warm SDR (HDR OFF | 42% | Warm 18%)"),
            new ViewingModePreset("MIDNIGHT_DARK", "Midnight Dark SDR", "8. Midnight Dark","SDR",      false, 24, 18, 14, 12, 66, 50, "8. Midnight Dark SDR (HDR OFF | 24% | Depth 14%)")
        };

        public static ViewingModePreset FindByIdOrName(string query)
        {
            if (string.IsNullOrEmpty(query))
            {
                return null;
            }
            string q = query.Trim();
            for (int i = 0; i < All.Length; i++)
            {
                if (string.Equals(All[i].Id, q, StringComparison.OrdinalIgnoreCase) ||
                    string.Equals(All[i].Name, q, StringComparison.OrdinalIgnoreCase))
                {
                    return All[i];
                }
            }
            return null;
        }
    }

    [DataContract]
    internal sealed class AppState
    {
        [DataMember] public bool UseCustomBrightness { get; set; }
        [DataMember] public bool HdrEnabled { get; set; }
        [DataMember] public string ActivePresetName { get; set; }
        [DataMember] public int PrimaryBrightness { get; set; }
        [DataMember] public int SecondaryBrightness { get; set; }
        [DataMember] public int BlackDepth { get; set; }
        [DataMember] public int AntiBlue { get; set; }
        [DataMember] public int Contrast { get; set; }
        [DataMember] public int Vibrance { get; set; }
        [DataMember] public bool KeepAwake { get; set; }
        [DataMember] public bool ExcludeFromCapture { get; set; }
        [DataMember] public bool UseDdc { get; set; }
        [DataMember] public bool SyncAutoHdr { get; set; }
        [DataMember] public string UpdatedAt { get; set; }

        public static AppState CreateDefault(bool liveHdr)
        {
            AppState s = new AppState();
            s.UseCustomBrightness = false;
            s.HdrEnabled = liveHdr;
            s.ActivePresetName = liveHdr ? "HDR Cinema / Game" : "Natural OLED SDR";
            s.PrimaryBrightness = 68;
            s.SecondaryBrightness = liveHdr ? 50 : 48;
            s.BlackDepth = liveHdr ? 12 : 16;
            s.AntiBlue = liveHdr ? 6 : 7;
            s.Contrast = liveHdr ? 70 : 71;
            s.Vibrance = liveHdr ? 51 : 50;
            s.KeepAwake = true;
            s.ExcludeFromCapture = true;
            s.UseDdc = true;
            s.SyncAutoHdr = true;
            s.UpdatedAt = DateTime.UtcNow.ToString("o");
            return s;
        }

        public void Clamp()
        {
            if (PrimaryBrightness < 0) PrimaryBrightness = 0;
            if (PrimaryBrightness > 100) PrimaryBrightness = 100;
            if (SecondaryBrightness < 0) SecondaryBrightness = 0;
            if (SecondaryBrightness > 100) SecondaryBrightness = 100;
            if (BlackDepth < 0) BlackDepth = 0;
            if (BlackDepth > 35) BlackDepth = 35;
            if (AntiBlue < 0) AntiBlue = 0;
            if (AntiBlue > 25) AntiBlue = 25;
            if (Contrast < 40) Contrast = 40;
            if (Contrast > 90) Contrast = 90;
            if (Vibrance < 45) Vibrance = 45;
            if (Vibrance > 68) Vibrance = 68;
            if (string.IsNullOrEmpty(ActivePresetName))
            {
                ActivePresetName = HdrEnabled ? "HDR Cinema / Game" : "Natural OLED SDR";
            }
        }
    }

    [DataContract]
    internal sealed class LegacyBrightnessState
    {
        [DataMember] public bool UseCustomBrightness { get; set; }
        [DataMember] public bool HdrEnabled { get; set; }
        [DataMember] public string ActivePresetName { get; set; }
        [DataMember] public int PrimaryBrightness { get; set; }
        [DataMember] public int SecondaryBrightness { get; set; }
        [DataMember] public int BlackDepth { get; set; }
        [DataMember] public int AntiBlue { get; set; }
        [DataMember] public int Contrast { get; set; }
        [DataMember] public int Vibrance { get; set; }
        [DataMember] public string UpdatedAt { get; set; }
    }

    [DataContract]
    internal sealed class SavedMonitorEntry
    {
        [DataMember] public string Key { get; set; }
        [DataMember] public string DeviceName { get; set; }
        [DataMember] public int PhysicalIndex { get; set; }
        [DataMember] public string Description { get; set; }
        [DataMember] public uint MinBrightness { get; set; }
        [DataMember] public uint OriginalBrightness { get; set; }
        [DataMember] public uint MaxBrightness { get; set; }
    }

    [DataContract]
    internal sealed class SavedBrightnessState
    {
        [DataMember] public bool Active { get; set; }
        [DataMember] public string SavedAtUtc { get; set; }
        [DataMember] public List<SavedMonitorEntry> Monitors { get; set; }
    }

    internal sealed class DisplaySnapshot
    {
        public string DeviceName;
        public string FriendlyName;
        public bool IsPrimary;
        public Rectangle Bounds;
        public double RefreshHz;
        public bool HdrSupported;
        public bool HdrActive;
        public uint SdrWhiteLevel;
        public bool DdcSupported;
        public string DdcKey;
        public string PhysicalDescription;
        public uint MinBrightness;
        public uint CurrentBrightness;
        public uint MaxBrightness;
        public bool WmiSupported;
    }

    internal sealed class Options
    {
        public string Mode = "flyout"; // flyout, tray, blackout, monitors-off, restore, status, selftest, config, preview, render-preview, version, help, apply
        public bool DpmsOff = false;
        public int OpacityPercent = 100;
        public bool UseDdc = true;
        public bool ExcludeFromCapture = true;
        public bool KeepAwake = true;
        public bool Silent = false;
        public bool ExplicitBlackoutArg = false;
        public bool ExplicitFlyoutArg = false;
        public string PresetArg = null;
        public string HdrArg = null;
        public int BrightnessArg = -1;
        public string RenderPreviewPath = null;
        public IntPtr PreviewParentHwnd = IntPtr.Zero;
        public IntPtr ConfigOwnerHwnd = IntPtr.Zero;

        public static Options Parse(string[] args)
        {
            Options opt = new Options();
            if (args == null || args.Length == 0)
            {
                return opt;
            }

            for (int i = 0; i < args.Length; i++)
            {
                string raw = args[i] ?? string.Empty;
                string trimmed = raw.Trim();
                string low = trimmed.ToLowerInvariant();
                if (low.Length == 0)
                {
                    continue;
                }

                if (low == "--flyout" || low == "-flyout")
                {
                    opt.Mode = "flyout";
                    opt.ExplicitFlyoutArg = true;
                }
                else if (low == "--tray" || low == "-tray")
                {
                    opt.Mode = "tray";
                }
                else if (low == "--blackout" || low == "/s" || low == "-s")
                {
                    opt.Mode = "blackout";
                    opt.ExplicitBlackoutArg = true;
                }
                else if (low == "--dpms-off" || low == "-dpms-off")
                {
                    opt.DpmsOff = true;
                }
                else if (low == "--monitors-off" || low == "-monitors-off")
                {
                    opt.Mode = "monitors-off";
                }
                else if (low == "--restore" || low == "--exit")
                {
                    opt.Mode = "restore";
                }
                else if (low == "--status")
                {
                    opt.Mode = "status";
                }
                else if (low == "--self-test")
                {
                    opt.Mode = "selftest";
                }
                else if (low == "--version" || low == "-v")
                {
                    opt.Mode = "version";
                }
                else if (low == "--help" || low == "-h" || low == "/?")
                {
                    opt.Mode = "help";
                }
                else if (low == "--no-ddc")
                {
                    opt.UseDdc = false;
                }
                else if (low == "--no-capture-bypass")
                {
                    opt.ExcludeFromCapture = false;
                }
                else if (low == "--no-keep-awake")
                {
                    opt.KeepAwake = false;
                }
                else if (low == "--silent")
                {
                    opt.Silent = true;
                }
                else if (low == "--render-preview" && i + 1 < args.Length)
                {
                    opt.Mode = "render-preview";
                    opt.RenderPreviewPath = args[i + 1];
                    i++;
                }
                else if (low == "--mode" && i + 1 < args.Length)
                {
                    opt.Mode = "apply";
                    opt.PresetArg = args[i + 1];
                    i++;
                }
                else if (low == "--hdr" && i + 1 < args.Length)
                {
                    opt.Mode = "apply";
                    opt.HdrArg = args[i + 1].Trim().ToLowerInvariant();
                    i++;
                }
                else if (low == "--brightness" && i + 1 < args.Length)
                {
                    int bv;
                    if (int.TryParse(args[i + 1], out bv))
                    {
                        opt.Mode = "apply";
                        opt.BrightnessArg = bv < 0 ? 0 : (bv > 100 ? 100 : bv);
                    }
                    i++;
                }
                else if (low == "--opacity" && i + 1 < args.Length)
                {
                    int val;
                    if (int.TryParse(args[i + 1], out val))
                    {
                        opt.OpacityPercent = ClampOpacity(val);
                    }
                    i++;
                }
                else if (low.StartsWith("--opacity="))
                {
                    int val;
                    if (int.TryParse(low.Substring("--opacity=".Length), out val))
                    {
                        opt.OpacityPercent = ClampOpacity(val);
                    }
                }
                else if (low == "/c" || low == "-c" || low == "--config" || low.StartsWith("/c:") || low.StartsWith("-c:"))
                {
                    opt.Mode = "config";
                    int colon = low.IndexOf(':');
                    if (colon >= 0)
                    {
                        long hwndVal;
                        if (long.TryParse(low.Substring(colon + 1), out hwndVal))
                        {
                            opt.ConfigOwnerHwnd = new IntPtr(hwndVal);
                        }
                    }
                }
                else if (low == "/p" || low == "-p" || low.StartsWith("/p:") || low.StartsWith("-p:"))
                {
                    opt.Mode = "preview";
                    int colon = low.IndexOf(':');
                    if (colon >= 0)
                    {
                        long hwndVal;
                        if (long.TryParse(low.Substring(colon + 1), out hwndVal))
                        {
                            opt.PreviewParentHwnd = new IntPtr(hwndVal);
                        }
                    }
                    else if (i + 1 < args.Length)
                    {
                        long hwndVal;
                        if (long.TryParse(args[i + 1], out hwndVal))
                        {
                            opt.PreviewParentHwnd = new IntPtr(hwndVal);
                        }
                        i++;
                    }
                }
            }

            return opt;
        }

        private static int ClampOpacity(int value)
        {
            if (value < 20) return 20;
            if (value > 100) return 100;
            return value;
        }
    }
}
