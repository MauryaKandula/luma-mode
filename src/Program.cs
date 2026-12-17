using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace LumaMode
{
    internal static class Program
    {
        private const string VersionString = "LumaMode v2.0.0";

        private static void EnsureConsoleAttached()
        {
            IntPtr stdOut = NativeMethods.GetStdHandle(NativeMethods.STD_OUTPUT_HANDLE);
            uint fileType = stdOut != IntPtr.Zero ? NativeMethods.GetFileType(stdOut) : NativeMethods.FILE_TYPE_UNKNOWN;
            if (fileType == NativeMethods.FILE_TYPE_UNKNOWN)
            {
                NativeMethods.AttachConsole(NativeMethods.ATTACH_PARENT_PROCESS);
            }
        }

        private static void InitDpiAwareness()
        {
            try
            {
                if (!NativeMethods.SetProcessDpiAwarenessContext(NativeMethods.DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
                {
                    NativeMethods.SetProcessDPIAware();
                }
            }
            catch
            {
                try { NativeMethods.SetProcessDPIAware(); } catch { }
            }
        }

        private static bool IsInstanceRunning()
        {
            bool createdNew;
            using (Mutex m = new Mutex(false, IpcNames.MutexName, out createdNew))
            {
                return !createdNew;
            }
        }

        private static bool SignalExistingInstance(string eventName)
        {
            try
            {
                EventWaitHandle ev = EventWaitHandle.OpenExisting(eventName);
                try
                {
                    ev.Set();
                    return true;
                }
                finally
                {
                    ev.Close();
                }
            }
            catch
            {
                return false;
            }
        }

        private static int RunStatus(DisplayEngine engine)
        {
            EnsureConsoleAttached();
            bool running = IsInstanceRunning();
            bool pending = engine.HasPendingBlackoutRecovery();
            List<DisplaySnapshot> displays = engine.ProbeDisplays();
            AppState state = engine.LoadAppState(engine.GetPrimaryHdrState());
            bool nvApi = engine.IsNvApiAvailable();

            StringBuilder sb = new StringBuilder();
            sb.AppendLine("{");
            sb.AppendLine(string.Format("  \"Version\": \"{0}\",", VersionString));
            sb.AppendLine(string.Format("  \"RunningInstance\": {0},", running ? "true" : "false"));
            sb.AppendLine(string.Format("  \"PendingBlackoutRecovery\": {0},", pending ? "true" : "false"));
            sb.AppendLine(string.Format("  \"NvApiAvailable\": {0},", nvApi ? "true" : "false"));
            sb.AppendLine(string.Format("  \"AppStatePath\": \"{0}\",", EscapeJson(engine.AppStatePath)));
            sb.AppendLine(string.Format("  \"BlackoutStatePath\": \"{0}\",", EscapeJson(engine.BlackoutStatePath)));
            sb.AppendLine(string.Format("  \"ActivePreset\": \"{0}\",", EscapeJson(state.ActivePresetName)));
            sb.AppendLine(string.Format("  \"HdrEnabled\": {0},", state.HdrEnabled ? "true" : "false"));
            sb.AppendLine(string.Format("  \"PrimaryBrightness\": {0},", state.PrimaryBrightness));
            sb.AppendLine(string.Format("  \"SecondaryBrightness\": {0},", state.SecondaryBrightness));
            sb.AppendLine("  \"Displays\": [");
            for (int i = 0; i < displays.Count; i++)
            {
                DisplaySnapshot d = displays[i];
                sb.AppendLine("    {");
                sb.AppendLine(string.Format("      \"DeviceName\": \"{0}\",", EscapeJson(d.DeviceName)));
                sb.AppendLine(string.Format("      \"FriendlyName\": \"{0}\",", EscapeJson(d.FriendlyName)));
                sb.AppendLine(string.Format("      \"Primary\": {0},", d.IsPrimary ? "true" : "false"));
                sb.AppendLine(string.Format("      \"RefreshHz\": {0:F1},", d.RefreshHz));
                sb.AppendLine(string.Format("      \"HdrSupported\": {0},", d.HdrSupported ? "true" : "false"));
                sb.AppendLine(string.Format("      \"HdrActive\": {0},", d.HdrActive ? "true" : "false"));
                sb.AppendLine(string.Format("      \"SdrWhiteLevel\": {0},", d.SdrWhiteLevel));
                sb.AppendLine(string.Format("      \"DdcSupported\": {0},", d.DdcSupported ? "true" : "false"));
                sb.AppendLine(string.Format("      \"DdcKey\": \"{0}\",", EscapeJson(d.DdcKey)));
                sb.AppendLine(string.Format("      \"Brightness\": {0},", d.CurrentBrightness));
                sb.AppendLine(string.Format("      \"Bounds\": {{ \"Left\": {0}, \"Top\": {1}, \"Width\": {2}, \"Height\": {3} }}",
                    d.Bounds.Left, d.Bounds.Top, d.Bounds.Width, d.Bounds.Height));
                sb.Append("    }");
                if (i + 1 < displays.Count) sb.Append(",");
                sb.AppendLine();
            }
            sb.AppendLine("  ]");
            sb.AppendLine("}");
            Console.Write(sb.ToString());
            return 0;
        }

        private static int RunMonitorsOff(DisplayEngine engine)
        {
            EnsureConsoleAttached();
            int dimmed = engine.DimAllMonitorsForBlackout(false);
            int dpmOff = engine.SetMonitorsDpmPowerMode(NativeMethods.POWER_DPM_OFF);

            NativeWindow tmp = new NativeWindow();
            try
            {
                CreateParams cp = new CreateParams();
                cp.Caption = "LumaModeDpmsTrigger";
                tmp.CreateHandle(cp);
                if (tmp.Handle != IntPtr.Zero)
                {
                    NativeMethods.SendMessage(
                        tmp.Handle,
                        NativeMethods.WM_SYSCOMMAND,
                        new IntPtr(NativeMethods.SC_MONITORPOWER),
                        new IntPtr(NativeMethods.MONITOR_OFF));
                }
            }
            finally
            {
                if (tmp.Handle != IntPtr.Zero) tmp.DestroyHandle();
            }

            NativeMethods.SendNotifyMessage(
                NativeMethods.HWND_BROADCAST,
                NativeMethods.WM_SYSCOMMAND,
                new IntPtr(NativeMethods.SC_MONITORPOWER),
                new IntPtr(NativeMethods.MONITOR_OFF));

            SavedBrightnessState saved = engine.LoadBlackoutStateFile();
            int savedOriginals = (saved != null && saved.Monitors != null) ? saved.Monitors.Count : 0;

            StringBuilder sb = new StringBuilder();
            sb.AppendLine("{");
            sb.AppendLine(string.Format("  \"dimmed_monitors\": {0},", dimmed));
            sb.AppendLine(string.Format("  \"ddc_dpm_off_monitors\": {0},", dpmOff));
            sb.AppendLine("  \"sc_monitorpower_sent\": true,");
            sb.AppendLine(string.Format("  \"state_file\": \"{0}\",", EscapeJson(engine.BlackoutStatePath)));
            sb.AppendLine(string.Format("  \"saved_originals\": {0}", savedOriginals));
            sb.AppendLine("}");
            Console.Write(sb.ToString());
            return 0;
        }

        private static int RunRestore(DisplayEngine engine)
        {
            EnsureConsoleAttached();
            bool signaled = SignalExistingInstance(IpcNames.ExitRestoreEventName);
            if (signaled)
            {
                for (int i = 0; i < 25; i++)
                {
                    if (!IsInstanceRunning()) break;
                    Thread.Sleep(100);
                }
            }

            int directRestored = 0;
            if (engine.HasPendingBlackoutRecovery())
            {
                directRestored = engine.RestoreBlackoutMonitors(false);
            }
            else
            {
                engine.WakeAllMonitors();
            }

            NativeMethods.SetThreadExecutionState(NativeMethods.ES_CONTINUOUS);
            Console.WriteLine(string.Format("LumaMode restore complete (signaled_running={0}, direct_restored={1}).",
                signaled ? "true" : "false", directRestored));
            return 0;
        }

        private static int RunApply(DisplayEngine engine, Options opt)
        {
            EnsureConsoleAttached();
            AppState state = engine.LoadAppState(engine.GetPrimaryHdrState());

            if (!string.IsNullOrEmpty(opt.PresetArg))
            {
                ViewingModePreset preset = ViewingModePreset.FindByIdOrName(opt.PresetArg);
                if (preset == null)
                {
                    Console.WriteLine("Unknown preset: " + opt.PresetArg);
                    return 1;
                }
                state.HdrEnabled = preset.Hdr;
                state.PrimaryBrightness = preset.PriBri;
                state.SecondaryBrightness = preset.SecBri;
                state.BlackDepth = preset.BlackDepth;
                state.AntiBlue = preset.AntiBlue;
                state.Contrast = preset.Contrast;
                state.Vibrance = preset.Vibrance;
                state.ActivePresetName = preset.Name;
            }

            if (!string.IsNullOrEmpty(opt.HdrArg))
            {
                state.HdrEnabled = (opt.HdrArg == "on" || opt.HdrArg == "1" || opt.HdrArg == "true");
            }

            if (opt.BrightnessArg >= 0)
            {
                state.PrimaryBrightness = opt.BrightnessArg;
                state.SecondaryBrightness = opt.BrightnessArg;
            }

            state.UseCustomBrightness = true;
            engine.SaveAppState(state);
            engine.SetHdrAndLevelsSync(
                state.HdrEnabled,
                state.PrimaryBrightness,
                state.SecondaryBrightness,
                state.Contrast,
                state.Vibrance,
                state.BlackDepth,
                state.AntiBlue,
                opt.UseDdc && state.UseDdc,
                state.SyncAutoHdr);

            Console.WriteLine(string.Format("Applied: {0} | HDR={1} | Brightness={2}%/{3}%",
                state.ActivePresetName, state.HdrEnabled ? "ON" : "OFF", state.PrimaryBrightness, state.SecondaryBrightness));
            return 0;
        }

        private static void PrintHelp()
        {
            EnsureConsoleAttached();
            Console.WriteLine(VersionString + " — Native Windows HDR10, DDC/CI Brightness, Viewing Modes & Stealth Blackout");
            Console.WriteLine();
            Console.WriteLine("Usage: LumaMode.exe [options]");
            Console.WriteLine("  --flyout                 Open the Control Center flyout near system tray (default)");
            Console.WriteLine("  --tray                   Start quietly in the System Tray");
            Console.WriteLine("  --mode <id>              Apply preset (HDR_CINEMA, HDR_VIVID, HDR_DARK, 4K_RAW,");
            Console.WriteLine("                           OLED_NATURAL, COMFORT_DAILY, EYECARE_WARM, MIDNIGHT_DARK)");
            Console.WriteLine("  --hdr <on|off>           Switch Master HDR10 state");
            Console.WriteLine("  --brightness <0-100>     Set display brightness percentage");
            Console.WriteLine("  --blackout | /s          Activate per-monitor stealth blackout + 0% backlight + keep-awake");
            Console.WriteLine("  --dpms-off               Combined with --blackout, also send DPMS monitor standby");
            Console.WriteLine("  --monitors-off           One-shot DDC/CI dim + DPM Off (0xD6=4) + DPMS standby");
            Console.WriteLine("  --restore | --exit       Wake monitors, restore brightness, and cleanly exit");
            Console.WriteLine("  --status                 Print read-only JSON diagnostics for all displays");
            Console.WriteLine("  --self-test              Run non-destructive automated verification suite");
            Console.WriteLine("  --render-preview <path>  Render Flyout UI screenshot offscreen to PNG");
            Console.WriteLine("  /c | /p <hwnd>           Windows Screen Saver config dialog / preview");
            Console.WriteLine("  --version | --help       Show version or help");
        }

        private static string EscapeJson(string s)
        {
            if (s == null) return string.Empty;
            return s.Replace("\\", "\\\\").Replace("\"", "\\\"");
        }

        [STAThread]
        public static int Main(string[] args)
        {
            InitDpiAwareness();
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            Options options = Options.Parse(args);
            DisplayEngine engine = new DisplayEngine(null);

            if (options.Mode == "version")
            {
                EnsureConsoleAttached();
                Console.WriteLine(VersionString);
                return 0;
            }
            if (options.Mode == "help")
            {
                PrintHelp();
                return 0;
            }
            if (options.Mode == "status")
            {
                return RunStatus(engine);
            }
            if (options.Mode == "restore")
            {
                return RunRestore(engine);
            }
            if (options.Mode == "monitors-off")
            {
                return RunMonitorsOff(engine);
            }
            if (options.Mode == "apply")
            {
                return RunApply(engine, options);
            }
            if (options.Mode == "selftest")
            {
                EnsureConsoleAttached();
                return SelfTestRunner.Run();
            }
            if (options.Mode == "render-preview")
            {
                EnsureConsoleAttached();
                List<DisplaySnapshot> displays = engine.ProbeDisplays();
                AppState state = engine.LoadAppState(engine.GetPrimaryHdrState());
                using (FlyoutForm form = new FlyoutForm(LumaModeApp.LoadOrCreateAppIcon()))
                {
                    form.SyncFromState(state, displays, engine.IsNvApiAvailable(), false, true);
                    form.RenderPreviewPng(options.RenderPreviewPath);
                }
                Console.WriteLine("Rendered preview: " + options.RenderPreviewPath);
                return 0;
            }
            if (options.Mode == "preview")
            {
                if (options.PreviewParentHwnd == IntPtr.Zero || !NativeMethods.IsWindow(options.PreviewParentHwnd))
                {
                    return 0;
                }
                using (PreviewHostForm preview = new PreviewHostForm(options.PreviewParentHwnd))
                {
                    Application.Run(preview);
                }
                return 0;
            }
            if (options.Mode == "config")
            {
                using (ConfigDialog dlg = new ConfigDialog(
                    engine,
                    delegate
                    {
                        if (!SignalExistingInstance(IpcNames.FlyoutEventName))
                        {
                            Process.Start(Application.ExecutablePath, "--flyout");
                        }
                    },
                    delegate
                    {
                        if (!SignalExistingInstance(IpcNames.BlackoutOnEventName))
                        {
                            Process.Start(Application.ExecutablePath, "--blackout");
                        }
                    },
                    delegate
                    {
                        RunRestore(engine);
                    }))
                {
                    Application.Run(dlg);
                }
                return 0;
            }

            bool createdNew;
            using (Mutex singleInstanceMutex = new Mutex(true, IpcNames.MutexName, out createdNew))
            {
                if (!createdNew)
                {
                    if (options.DpmsOff)
                    {
                        SignalExistingInstance(IpcNames.DpmsOffEventName);
                    }
                    else if (options.ExplicitBlackoutArg || options.Mode == "blackout")
                    {
                        SignalExistingInstance(IpcNames.BlackoutOnEventName);
                    }
                    else if (options.Mode == "flyout")
                    {
                        SignalExistingInstance(IpcNames.FlyoutEventName);
                    }
                    else
                    {
                        // --tray when already running: no-op exit 0 cleanly
                    }
                    return 0;
                }

                try
                {
                    using (LumaModeApp app = new LumaModeApp(options, engine))
                    {
                        Application.Run(app);
                    }
                }
                finally
                {
                    try { singleInstanceMutex.ReleaseMutex(); } catch { }
                }
            }

            return 0;
        }
    }
}
