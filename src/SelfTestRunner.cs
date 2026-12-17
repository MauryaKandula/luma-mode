using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Text;
using System.Windows.Forms;

namespace LumaMode
{
    internal static class SelfTestRunner
    {
        public static int Run()
        {
            string tempDir = Path.Combine(Path.GetTempPath(), "LumaMode_SelfTest_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(tempDir);

            DisplayEngine engine = new DisplayEngine(tempDir);
            List<VeilWindow> veils = new List<VeilWindow>();
            Form targetForm = null;
            OsdPillForm osdPill = null;
            HotkeyHostWindow hkHost = null;
            FlyoutForm flyout = null;

            bool displaysDetectedOk = false;
            bool friendlyNamesOk = true;
            bool oledLutMathOk = true;
            bool eightModesOk = false;
            bool veilBoundsExactOk = true;
            bool veilExStylesOk = true;
            bool veilCaptureExcludeOk = true;
            bool veilClickThroughOk = false;
            bool veilZeroFocusStealOk = false;
            bool osdPillNoActivateOk = false;
            bool keepAwakeApiOk = false;
            bool crashRecoveryGuardOk = false;
            bool hotkeysRegisterOk = false;
            bool cliAndScrParseOk = false;
            bool flyoutInstantiationOk = false;

            int detectedCount = 0;
            int ddcCount = 0;

            try
            {
                // 1. Display probe & friendly names
                List<DisplaySnapshot> displays = engine.ProbeDisplays();
                detectedCount = displays.Count;
                displaysDetectedOk = (detectedCount >= 1);
                for (int i = 0; i < displays.Count; i++)
                {
                    if (string.IsNullOrEmpty(displays[i].FriendlyName)) friendlyNamesOk = false;
                    if (displays[i].DdcSupported) ddcCount++;
                }

                // 2. 8 Viewing Modes + OLED Gamma LUT math check
                int hdrCount = 0;
                int sdrCount = 0;
                for (int m = 0; m < ViewingModePreset.All.Length; m++)
                {
                    ViewingModePreset p = ViewingModePreset.All[m];
                    if (p.Hdr) hdrCount++;
                    else sdrCount++;

                    ushort[] ramp = DisplayEngine.BuildOledAntiBlueRamp(p.PriBri, p.BlackDepth, p.AntiBlue);
                    if (ramp == null || ramp.Length != 768)
                    {
                        oledLutMathOk = false;
                        break;
                    }
                    for (int ch = 0; ch < 3; ch++)
                    {
                        int off = ch * 256;
                        for (int idx = 1; idx < 256; idx++)
                        {
                            if (ramp[off + idx] < ramp[off + idx - 1])
                            {
                                oledLutMathOk = false;
                            }
                        }
                    }
                    // Anti-blue reduces blue white-point vs red white-point when antiBlue > 0
                    if (p.AntiBlue > 0 && ramp[767] > ramp[255])
                    {
                        oledLutMathOk = false;
                    }
                }
                eightModesOk = (ViewingModePreset.All.Length == 8 && hdrCount == 3 && sdrCount == 5);

                // 3. Crash recovery guard (dryRun=true in tempDir)
                engine.DimAllMonitorsForBlackout(true);
                SavedBrightnessState snap1 = engine.LoadBlackoutStateFile();
                if (snap1 != null && snap1.Active)
                {
                    int origCount = snap1.Monitors != null ? snap1.Monitors.Count : 0;
                    uint firstOrig = origCount > 0 ? snap1.Monitors[0].OriginalBrightness : 0u;
                    engine.DimAllMonitorsForBlackout(true);
                    SavedBrightnessState snap2 = engine.LoadBlackoutStateFile();
                    if (snap2 != null && snap2.Active &&
                        (snap2.Monitors != null ? snap2.Monitors.Count : 0) == origCount &&
                        (origCount == 0 || snap2.Monitors[0].OriginalBrightness == firstOrig))
                    {
                        engine.RestoreBlackoutMonitors(true);
                        crashRecoveryGuardOk = !File.Exists(engine.BlackoutStatePath);
                    }
                }

                // 4. Target window for focus & click-through tests
                Screen primary = Screen.PrimaryScreen;
                targetForm = new Form();
                targetForm.FormBorderStyle = FormBorderStyle.None;
                targetForm.StartPosition = FormStartPosition.Manual;
                targetForm.TopMost = true;
                targetForm.BackColor = Color.DarkBlue;
                targetForm.Bounds = new Rectangle(primary.Bounds.Left + 240, primary.Bounds.Top + 180, 400, 300);
                targetForm.Show();
                targetForm.Activate();
                NativeMethods.SetForegroundWindow(targetForm.Handle);
                Application.DoEvents();
                IntPtr beforeFg = NativeMethods.GetForegroundWindow();

                // 5. VeilWindow checks across all screens
                Screen[] screens = Screen.AllScreens;
                uint requiredVeilEx =
                    NativeMethods.WS_EX_TOPMOST |
                    NativeMethods.WS_EX_LAYERED |
                    NativeMethods.WS_EX_TRANSPARENT |
                    NativeMethods.WS_EX_NOACTIVATE |
                    NativeMethods.WS_EX_TOOLWINDOW;

                for (int i = 0; i < screens.Length; i++)
                {
                    VeilWindow v = new VeilWindow();
                    veils.Add(v);
                    v.ShowOnBounds(screens[i].Bounds, 255, true, false);
                }
                Application.DoEvents();
                IntPtr afterFg = NativeMethods.GetForegroundWindow();

                for (int i = 0; i < screens.Length; i++)
                {
                    VeilWindow v = veils[i];
                    NativeMethods.RECT wr;
                    NativeMethods.GetWindowRect(v.Handle, out wr);
                    if (wr.Left != screens[i].Bounds.Left ||
                        wr.Top != screens[i].Bounds.Top ||
                        (wr.Right - wr.Left) != screens[i].Bounds.Width ||
                        (wr.Bottom - wr.Top) != screens[i].Bounds.Height)
                    {
                        veilBoundsExactOk = false;
                    }

                    long ex = NativeMethods.GetWindowLongAuto(v.Handle, NativeMethods.GWL_EXSTYLE);
                    if (((uint)ex & requiredVeilEx) != requiredVeilEx) veilExStylesOk = false;

                    uint aff = 0;
                    if (!NativeMethods.GetWindowDisplayAffinity(v.Handle, out aff) || aff != NativeMethods.WDA_EXCLUDEFROMCAPTURE)
                    {
                        veilCaptureExcludeOk = false;
                    }

                    v.EnsureTopMostWithoutFocus();
                }
                Application.DoEvents();
                IntPtr afterTopMostFg = NativeMethods.GetForegroundWindow();

                bool fgIsVeil = false;
                for (int i = 0; i < veils.Count; i++)
                {
                    if (afterFg == veils[i].Handle || afterTopMostFg == veils[i].Handle) fgIsVeil = true;
                }
                veilZeroFocusStealOk = (!fgIsVeil && afterFg == beforeFg && afterTopMostFg == beforeFg);

                NativeMethods.POINT pt;
                pt.X = targetForm.Bounds.Left + targetForm.Bounds.Width / 2;
                pt.Y = targetForm.Bounds.Top + targetForm.Bounds.Height / 2;
                IntPtr hitHwnd = NativeMethods.WindowFromPoint(pt);
                bool hitIsVeil = false;
                for (int i = 0; i < veils.Count; i++)
                {
                    if (hitHwnd == veils[i].Handle) hitIsVeil = true;
                }
                veilClickThroughOk = (!hitIsVeil && hitHwnd == targetForm.Handle);

                for (int i = 0; i < veils.Count; i++) veils[i].HideVeil();

                // 6. Non-activating OSD Pill check
                osdPill = new OsdPillForm();
                osdPill.ShowToast("LumaMode SelfTest", 68, true);
                Application.DoEvents();
                IntPtr osdFg = NativeMethods.GetForegroundWindow();
                uint reqOsdEx =
                    NativeMethods.WS_EX_TOPMOST |
                    NativeMethods.WS_EX_TRANSPARENT |
                    NativeMethods.WS_EX_NOACTIVATE |
                    NativeMethods.WS_EX_TOOLWINDOW;
                long osdEx = NativeMethods.GetWindowLongAuto(osdPill.Handle, NativeMethods.GWL_EXSTYLE);
                osdPillNoActivateOk = (osdFg != osdPill.Handle && osdFg == beforeFg && (((uint)osdEx & reqOsdEx) == reqOsdEx));

                // 7. Keep-awake API check
                uint prevState = NativeMethods.SetThreadExecutionState(
                    NativeMethods.ES_CONTINUOUS | NativeMethods.ES_SYSTEM_REQUIRED | NativeMethods.ES_DISPLAY_REQUIRED);
                uint resetState = NativeMethods.SetThreadExecutionState(NativeMethods.ES_CONTINUOUS);
                keepAwakeApiOk = (prevState != 0 && resetState != 0);

                // 8. All 8 hotkeys register & unregister cleanly
                hkHost = new HotkeyHostWindow();
                uint mod = NativeMethods.MOD_CONTROL | NativeMethods.MOD_ALT;
                bool r1 = hkHost.Register(901, mod, Keys.Up, false);
                bool r2 = hkHost.Register(902, mod, Keys.Down, false);
                bool r3 = hkHost.Register(903, mod, Keys.M, true);
                bool r4 = hkHost.Register(904, mod, Keys.H, true);
                bool r5 = hkHost.Register(905, mod, Keys.B, true);
                bool r6 = hkHost.Register(906, mod, Keys.O, true);
                bool r7 = hkHost.Register(907, mod, Keys.L, true);
                bool r8 = hkHost.Register(908, mod, Keys.Q, true);
                for (int id = 901; id <= 908; id++) hkHost.Unregister(id);
                hotkeysRegisterOk = (r1 && r2 && r3 && r4 && r5 && r6 && r7 && r8);

                // 9. CLI & .scr argument parse check
                Options oFly = Options.Parse(new string[] { "--flyout" });
                Options oS = Options.Parse(new string[] { "/s" });
                Options oC = Options.Parse(new string[] { "/c:12345" });
                Options oP = Options.Parse(new string[] { "/p", "67890" });
                Options oMo = Options.Parse(new string[] { "--monitors-off" });
                Options oR = Options.Parse(new string[] { "--restore" });
                Options oMode = Options.Parse(new string[] { "--mode", "HDR_DARK", "--brightness", "40" });
                cliAndScrParseOk =
                    oFly.Mode == "flyout" &&
                    oS.Mode == "blackout" &&
                    oC.Mode == "config" && oC.ConfigOwnerHwnd == new IntPtr(12345) &&
                    oP.Mode == "preview" && oP.PreviewParentHwnd == new IntPtr(67890) &&
                    oMo.Mode == "monitors-off" &&
                    oR.Mode == "restore" &&
                    oMode.Mode == "apply" && oMode.PresetArg == "HDR_DARK" && oMode.BrightnessArg == 40;

                // 10. FlyoutForm instantiation & offscreen draw check
                flyout = new FlyoutForm(null);
                AppState testState = AppState.CreateDefault(true);
                flyout.SyncFromState(testState, displays, engine.IsNvApiAvailable(), false, false);
                string previewOut = Path.Combine(tempDir, "flyout_test.png");
                flyout.RenderPreviewPng(previewOut);
                flyoutInstantiationOk = File.Exists(previewOut) && new FileInfo(previewOut).Length > 1024;
            }
            finally
            {
                for (int i = 0; i < veils.Count; i++)
                {
                    veils[i].HideVeil();
                    veils[i].Dispose();
                }
                if (osdPill != null) osdPill.Dispose();
                if (flyout != null) flyout.Dispose();
                if (targetForm != null) targetForm.Dispose();
                if (hkHost != null) hkHost.Dispose();
                try { Directory.Delete(tempDir, true); } catch { }
            }

            bool allPassed =
                displaysDetectedOk &&
                friendlyNamesOk &&
                oledLutMathOk &&
                eightModesOk &&
                veilBoundsExactOk &&
                veilExStylesOk &&
                veilCaptureExcludeOk &&
                veilClickThroughOk &&
                veilZeroFocusStealOk &&
                osdPillNoActivateOk &&
                keepAwakeApiOk &&
                crashRecoveryGuardOk &&
                hotkeysRegisterOk &&
                cliAndScrParseOk &&
                flyoutInstantiationOk;

            StringBuilder json = new StringBuilder();
            json.AppendLine("{");
            json.AppendLine(string.Format("  \"all_passed\": {0},", BoolJson(allPassed)));
            json.AppendLine(string.Format("  \"detected_displays\": {0},", detectedCount));
            json.AppendLine(string.Format("  \"ddc_monitors\": {0},", ddcCount));
            json.AppendLine(string.Format("  \"displays_detected_ok\": {0},", BoolJson(displaysDetectedOk)));
            json.AppendLine(string.Format("  \"friendly_names_ok\": {0},", BoolJson(friendlyNamesOk)));
            json.AppendLine(string.Format("  \"oled_lut_math_ok\": {0},", BoolJson(oledLutMathOk)));
            json.AppendLine(string.Format("  \"eight_modes_ok\": {0},", BoolJson(eightModesOk)));
            json.AppendLine(string.Format("  \"veil_bounds_exact_ok\": {0},", BoolJson(veilBoundsExactOk)));
            json.AppendLine(string.Format("  \"veil_ex_styles_ok\": {0},", BoolJson(veilExStylesOk)));
            json.AppendLine(string.Format("  \"veil_capture_exclude_ok\": {0},", BoolJson(veilCaptureExcludeOk)));
            json.AppendLine(string.Format("  \"veil_click_through_ok\": {0},", BoolJson(veilClickThroughOk)));
            json.AppendLine(string.Format("  \"veil_zero_focus_steal_ok\": {0},", BoolJson(veilZeroFocusStealOk)));
            json.AppendLine(string.Format("  \"osd_pill_noactivate_ok\": {0},", BoolJson(osdPillNoActivateOk)));
            json.AppendLine(string.Format("  \"keep_awake_api_ok\": {0},", BoolJson(keepAwakeApiOk)));
            json.AppendLine(string.Format("  \"crash_recovery_guard_ok\": {0},", BoolJson(crashRecoveryGuardOk)));
            json.AppendLine(string.Format("  \"hotkeys_register_ok\": {0},", BoolJson(hotkeysRegisterOk)));
            json.AppendLine(string.Format("  \"cli_and_scr_parse_ok\": {0},", BoolJson(cliAndScrParseOk)));
            json.AppendLine(string.Format("  \"flyout_instantiation_ok\": {0}", BoolJson(flyoutInstantiationOk)));
            json.AppendLine("}");

            Console.Write(json.ToString());
            return allPassed ? 0 : 1;
        }

        private static string BoolJson(bool v)
        {
            return v ? "true" : "false";
        }
    }
}
