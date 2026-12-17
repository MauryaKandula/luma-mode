using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace LumaMode
{
    internal sealed class HotkeyHostWindow : NativeWindow, IDisposable
    {
        public event Action<int> HotkeyPressed;
        public event Action<int> IpcCommandReceived;
        public event Action DisplayChangedReceived;

        public HotkeyHostWindow()
        {
            CreateParams cp = new CreateParams();
            cp.Caption = "LumaModeHotkeyHost";
            cp.Parent = NativeMethods.HWND_MESSAGE;
            CreateHandle(cp);
        }

        public bool Register(int id, uint modifiers, Keys key, bool noRepeat)
        {
            if (Handle == IntPtr.Zero) return false;
            uint flags = modifiers | (noRepeat ? NativeMethods.MOD_NOREPEAT : 0u);
            return NativeMethods.RegisterHotKey(Handle, id, flags, (uint)key);
        }

        public void Unregister(int id)
        {
            if (Handle != IntPtr.Zero)
            {
                NativeMethods.UnregisterHotKey(Handle, id);
            }
        }

        protected override void WndProc(ref Message m)
        {
            if (m.Msg == NativeMethods.WM_HOTKEY)
            {
                Action<int> h = HotkeyPressed;
                if (h != null) h(m.WParam.ToInt32());
                return;
            }
            if (m.Msg == NativeMethods.WM_APP_IPC)
            {
                Action<int> ipc = IpcCommandReceived;
                if (ipc != null) ipc(m.WParam.ToInt32());
                return;
            }
            if (m.Msg == NativeMethods.WM_APP_DISPLAY_CHANGED)
            {
                Action d = DisplayChangedReceived;
                if (d != null) d();
                return;
            }
            base.WndProc(ref m);
        }

        public void Dispose()
        {
            if (Handle != IntPtr.Zero)
            {
                DestroyHandle();
            }
        }
    }

    internal sealed class PreviewHostForm : Form
    {
        private readonly IntPtr _parentHwnd;
        private readonly System.Windows.Forms.Timer _watchTimer;

        public PreviewHostForm(IntPtr parentHwnd)
        {
            _parentHwnd = parentHwnd;
            FormBorderStyle = FormBorderStyle.None;
            ShowInTaskbar = false;
            BackColor = Color.FromArgb(13, 16, 23);

            NativeMethods.RECT rc;
            if (NativeMethods.GetClientRect(parentHwnd, out rc))
            {
                Size = new Size(Math.Max(1, rc.Right - rc.Left), Math.Max(1, rc.Bottom - rc.Top));
                Location = new Point(0, 0);
            }

            _watchTimer = new System.Windows.Forms.Timer();
            _watchTimer.Interval = 500;
            _watchTimer.Tick += delegate
            {
                if (!NativeMethods.IsWindow(_parentHwnd))
                {
                    _watchTimer.Stop();
                    Close();
                }
            };
            _watchTimer.Start();
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            NativeMethods.SetParent(Handle, _parentHwnd);
            long style = NativeMethods.GetWindowLongAuto(Handle, NativeMethods.GWL_STYLE);
            style = (style & ~unchecked((long)NativeMethods.WS_POPUP)) | NativeMethods.WS_CHILD;
            NativeMethods.SetWindowLongAuto(Handle, NativeMethods.GWL_STYLE, style);

            NativeMethods.RECT rc;
            if (NativeMethods.GetClientRect(_parentHwnd, out rc))
            {
                NativeMethods.SetWindowPos(
                    Handle,
                    IntPtr.Zero,
                    0, 0,
                    Math.Max(1, rc.Right - rc.Left),
                    Math.Max(1, rc.Bottom - rc.Top),
                    NativeMethods.SWP_NOACTIVATE);
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.Clear(Color.FromArgb(13, 16, 23));
            using (Font f = new Font("Segoe UI", 9.0f, FontStyle.Bold))
            using (Brush b = new SolidBrush(Color.FromArgb(245, 184, 65)))
            {
                string txt = "LumaMode";
                SizeF sz = e.Graphics.MeasureString(txt, f);
                e.Graphics.DrawString(txt, f, b, (ClientSize.Width - sz.Width) / 2.0f, (ClientSize.Height - sz.Height) / 2.0f);
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing && _watchTimer != null)
            {
                _watchTimer.Stop();
                _watchTimer.Dispose();
            }
            base.Dispose(disposing);
        }
    }

    internal sealed class ConfigDialog : Form
    {
        public ConfigDialog(DisplayEngine engine, Action openFlyoutAction, Action blackoutAction, Action restoreAction)
        {
            Text = "LumaMode v2.0 — Display Modes, HDR & Screensaver";
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            MinimizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(560, 410);
            BackColor = Color.FromArgb(13, 16, 23);
            ForeColor = Color.FromArgb(242, 245, 250);

            Label title = new Label();
            title.Text = "LumaMode v2.0 — Display Control & Stealth Screensaver";
            title.Font = new Font("Segoe UI", 12f, FontStyle.Bold);
            title.ForeColor = Color.FromArgb(245, 184, 65);
            title.Location = new Point(18, 14);
            title.AutoSize = true;
            Controls.Add(title);

            Label sub = new Label();
            sub.Text = "8 HDR/SDR viewing modes, OLED gamma LUT, DDC/CI brightness, and focus-free stealth blackout.";
            sub.Font = new Font("Segoe UI", 9f);
            sub.ForeColor = Color.FromArgb(165, 175, 195);
            sub.Location = new Point(18, 42);
            sub.Size = new Size(524, 24);
            Controls.Add(sub);

            TextBox box = new TextBox();
            box.Multiline = true;
            box.ReadOnly = true;
            box.ScrollBars = ScrollBars.Vertical;
            box.BackColor = Color.FromArgb(18, 22, 32);
            box.ForeColor = Color.FromArgb(220, 228, 240);
            box.Font = new Font("Consolas", 8.8f);
            box.Location = new Point(18, 74);
            box.Size = new Size(524, 268);

            System.Text.StringBuilder sb = new System.Text.StringBuilder();
            sb.AppendLine("GLOBAL HOTKEYS:");
            sb.AppendLine("  Ctrl + Alt + L         Toggle LumaMode Control Center");
            sb.AppendLine("  Ctrl + Alt + M         Cycle 8 Viewing Modes (HDR + SDR)");
            sb.AppendLine("  Ctrl + Alt + H         Toggle Master HDR10 On / Off");
            sb.AppendLine("  Ctrl + Alt + Up/Down   Adjust Brightness (+/-5%)");
            sb.AppendLine("  Ctrl + Alt + B         Toggle Stealth Blackout ON / OFF");
            sb.AppendLine("  Ctrl + Alt + O         Hardware Monitors Off (DPMS + DDC/CI)");
            sb.AppendLine("  Ctrl + Alt + Q         Exit & Restore Brightness");
            sb.AppendLine();
            sb.AppendLine("DETECTED DISPLAYS:");
            List<DisplaySnapshot> displays = engine.ProbeDisplays();
            for (int i = 0; i < displays.Count; i++)
            {
                DisplaySnapshot d = displays[i];
                sb.AppendLine(string.Format("  {0} ({1}){2}  {3}x{4} @ {5:F0}Hz | HDR={6} | DDC={7} ({8})",
                    d.FriendlyName,
                    d.DeviceName,
                    d.IsPrimary ? " [Primary]" : string.Empty,
                    d.Bounds.Width, d.Bounds.Height,
                    d.RefreshHz > 0 ? d.RefreshHz : 60.0,
                    d.HdrSupported ? (d.HdrActive ? "ON" : "OFF") : "N/A",
                    d.DdcSupported ? d.CurrentBrightness.ToString() + "%" : "N/A",
                    d.DdcKey ?? "-"));
            }
            box.Text = sb.ToString();
            Controls.Add(box);

            Button bFly = new Button();
            bFly.Text = "Open Control Center";
            bFly.Location = new Point(18, 356);
            bFly.Size = new Size(148, 34);
            bFly.FlatStyle = FlatStyle.Flat;
            bFly.BackColor = Color.FromArgb(30, 82, 130);
            bFly.ForeColor = Color.White;
            bFly.Click += delegate { if (openFlyoutAction != null) openFlyoutAction(); Close(); };
            Controls.Add(bFly);

            Button bBlk = new Button();
            bBlk.Text = "Stealth Blackout";
            bBlk.Location = new Point(174, 356);
            bBlk.Size = new Size(126, 34);
            bBlk.FlatStyle = FlatStyle.Flat;
            bBlk.BackColor = Color.FromArgb(44, 52, 68);
            bBlk.ForeColor = Color.White;
            bBlk.Click += delegate { if (blackoutAction != null) blackoutAction(); Close(); };
            Controls.Add(bBlk);

            Button bRes = new Button();
            bRes.Text = "Restore Monitors";
            bRes.Location = new Point(308, 356);
            bRes.Size = new Size(134, 34);
            bRes.FlatStyle = FlatStyle.Flat;
            bRes.BackColor = Color.FromArgb(44, 52, 68);
            bRes.ForeColor = Color.White;
            bRes.Click += delegate { if (restoreAction != null) restoreAction(); };
            Controls.Add(bRes);

            Button bClose = new Button();
            bClose.Text = "Close";
            bClose.Location = new Point(450, 356);
            bClose.Size = new Size(92, 34);
            bClose.FlatStyle = FlatStyle.Flat;
            bClose.BackColor = Color.FromArgb(32, 36, 46);
            bClose.ForeColor = Color.White;
            bClose.Click += delegate { Close(); };
            Controls.Add(bClose);
        }
    }

    internal sealed class LumaModeApp : ApplicationContext
    {
        private const string StartupRunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
        private const string StartupValueName = "UltimateDisplayBrightnessTray";

        private const int HotkeyUp = 1;
        private const int HotkeyDown = 2;
        private const int HotkeyCycleMode = 3;
        private const int HotkeyToggleHdr = 4;
        private const int HotkeyToggleBlackout = 5;
        private const int HotkeyDpmsOff = 6;
        private const int HotkeyFlyout = 7;
        private const int HotkeyExit = 8;

        private const int IpcCmdFlyout = 1;
        private const int IpcCmdToggleBlackout = 2;
        private const int IpcCmdBlackoutOn = 3;
        private const int IpcCmdDpmsOff = 4;
        private const int IpcCmdExitRestore = 5;

        private readonly Options _options;
        private readonly DisplayEngine _engine;
        private readonly AppState _state;
        private readonly List<DisplaySnapshot> _displays;
        private readonly bool _nvApiAvailable;

        private readonly List<VeilWindow> _veils = new List<VeilWindow>();
        private FlyoutForm _flyout;
        private OsdPillForm _osdPill;
        private HotkeyHostWindow _hotkeyHost;
        private IntPtr _hotkeyHostHandle;
        private NotifyIcon _trayIcon;
        private Icon _appIcon;

        private System.Windows.Forms.Timer _debounceTimer;
        private System.Windows.Forms.Timer _topMostTimer;
        private System.Windows.Forms.Timer _keepAwakeTimer;
        private System.Windows.Forms.Timer _dpmsDelayTimer;

        private ManualResetEvent _stopIpcEvent = new ManualResetEvent(false);
        private EventWaitHandle _flyoutEvent;
        private EventWaitHandle _toggleBlackoutEvent;
        private EventWaitHandle _blackoutOnEvent;
        private EventWaitHandle _dpmsOffEvent;
        private EventWaitHandle _exitRestoreEvent;
        private EventWaitHandle _legacyShowEvent;
        private Thread _ipcThread;

        private ToolStripMenuItem _miHdrToggle;
        private ToolStripMenuItem _miBlackout;
        private ToolStripMenuItem _miKeepAwake;
        private ToolStripMenuItem _miCaptureBypass;
        private ToolStripMenuItem _miUseDdc;
        private ToolStripMenuItem _miStartup;
        private readonly Dictionary<string, ToolStripMenuItem> _modeMenuItems = new Dictionary<string, ToolStripMenuItem>(StringComparer.OrdinalIgnoreCase);

        private bool _blackoutActive;
        private bool _dpmsPending;
        private int _opacityPercent;
        private bool _exiting;
        private bool _resourcesDisposed;

        public LumaModeApp(Options options, DisplayEngine engine)
        {
            _options = options;
            _engine = engine;
            _displays = _engine.ProbeDisplays();
            _nvApiAvailable = _engine.IsNvApiAvailable();

            bool liveHdr = _engine.GetPrimaryHdrState();
            _state = _engine.LoadAppState(liveHdr);
            if (!options.UseDdc) _state.UseDdc = false;
            if (!options.ExcludeFromCapture) _state.ExcludeFromCapture = false;
            if (!options.KeepAwake) _state.KeepAwake = false;
            _opacityPercent = options.OpacityPercent;

            _appIcon = LoadOrCreateAppIcon();

            _hotkeyHost = new HotkeyHostWindow();
            _hotkeyHostHandle = _hotkeyHost.Handle;
            _hotkeyHost.HotkeyPressed += OnHotkeyPressed;
            _hotkeyHost.IpcCommandReceived += OnIpcCommandReceived;
            _hotkeyHost.DisplayChangedReceived += OnDisplayChangedUi;
            RegisterAllHotkeys();

            _osdPill = new OsdPillForm();
            _flyout = new FlyoutForm(_appIcon);
            WireFlyoutEvents();

            _trayIcon = new NotifyIcon();
            _trayIcon.Icon = _appIcon;
            _trayIcon.Text = "LumaMode — HDR & Viewing Modes";
            _trayIcon.ContextMenuStrip = BuildTrayMenu();
            _trayIcon.MouseClick += delegate(object s, MouseEventArgs e)
            {
                if (e.Button == MouseButtons.Left)
                {
                    ToggleFlyout();
                }
            };
            _trayIcon.Visible = true;

            _debounceTimer = new System.Windows.Forms.Timer();
            _debounceTimer.Interval = 140;
            _debounceTimer.Tick += delegate
            {
                _debounceTimer.Stop();
                _engine.SaveAppState(_state);
                _engine.QueueHardwareSyncAsync(
                    _state.HdrEnabled,
                    _state.PrimaryBrightness,
                    _state.SecondaryBrightness,
                    _state.Contrast,
                    _state.Vibrance,
                    _state.BlackDepth,
                    _state.AntiBlue,
                    _state.UseDdc);
            };

            _topMostTimer = new System.Windows.Forms.Timer();
            _topMostTimer.Interval = 2000;
            _topMostTimer.Tick += delegate
            {
                if (_blackoutActive)
                {
                    for (int i = 0; i < _veils.Count; i++)
                    {
                        _veils[i].EnsureTopMostWithoutFocus();
                    }
                }
            };

            _keepAwakeTimer = new System.Windows.Forms.Timer();
            _keepAwakeTimer.Interval = 30000;
            _keepAwakeTimer.Tick += delegate { RefreshKeepAwake(); };

            _dpmsDelayTimer = new System.Windows.Forms.Timer();
            _dpmsDelayTimer.Interval = 500;
            _dpmsDelayTimer.Tick += delegate
            {
                _dpmsDelayTimer.Stop();
                SendMonitorPowerOff();
            };

            SystemEvents.DisplaySettingsChanged += OnDisplaySettingsChanged;
            SystemEvents.SessionEnding += OnSessionEnding;
            AppDomain.CurrentDomain.ProcessExit += OnProcessExit;

            _flyoutEvent = new EventWaitHandle(false, EventResetMode.AutoReset, IpcNames.FlyoutEventName);
            _toggleBlackoutEvent = new EventWaitHandle(false, EventResetMode.AutoReset, IpcNames.ToggleBlackoutEventName);
            _blackoutOnEvent = new EventWaitHandle(false, EventResetMode.AutoReset, IpcNames.BlackoutOnEventName);
            _dpmsOffEvent = new EventWaitHandle(false, EventResetMode.AutoReset, IpcNames.DpmsOffEventName);
            _exitRestoreEvent = new EventWaitHandle(false, EventResetMode.AutoReset, IpcNames.ExitRestoreEventName);
            try
            {
                _legacyShowEvent = new EventWaitHandle(false, EventResetMode.AutoReset, IpcNames.LegacyShowEventName);
            }
            catch
            {
                _legacyShowEvent = null;
            }

            _ipcThread = new Thread(IpcListenLoop);
            _ipcThread.IsBackground = true;
            _ipcThread.Start();

            if (_state.KeepAwake)
            {
                RefreshKeepAwake();
                _keepAwakeTimer.Start();
            }

            SyncAllUi();

            if (options.Mode == "blackout")
            {
                SetBlackout(true, !options.Silent);
                if (options.DpmsOff)
                {
                    TriggerDpmsMonitorOff();
                }
            }
            else
            {
                ApplyInitialDisplayStateAsync(liveHdr);
                if (options.Mode == "flyout")
                {
                    _flyout.ShowNearTray();
                }
            }
        }

        private void ApplyInitialDisplayStateAsync(bool currentLiveHdr)
        {
            ThreadPool.QueueUserWorkItem(delegate
            {
                try
                {
                    if (_state.HdrEnabled != currentLiveHdr)
                    {
                        _engine.SetHdrAndLevelsSync(
                            _state.HdrEnabled,
                            _state.PrimaryBrightness,
                            _state.SecondaryBrightness,
                            _state.Contrast,
                            _state.Vibrance,
                            _state.BlackDepth,
                            _state.AntiBlue,
                            _state.UseDdc,
                            _state.SyncAutoHdr);
                    }
                    else
                    {
                        _engine.QueueLutPreviewAsync(
                            _state.HdrEnabled,
                            _state.PrimaryBrightness,
                            _state.SecondaryBrightness,
                            _state.BlackDepth,
                            _state.AntiBlue);
                        if (_state.UseCustomBrightness)
                        {
                            _engine.QueueHardwareSyncAsync(
                                _state.HdrEnabled,
                                _state.PrimaryBrightness,
                                _state.SecondaryBrightness,
                                _state.Contrast,
                                _state.Vibrance,
                                _state.BlackDepth,
                                _state.AntiBlue,
                                _state.UseDdc);
                        }
                    }
                }
                catch
                {
                }
            });
        }

        private void WireFlyoutEvents()
        {
            _flyout.MasterHdrToggleRequested += delegate { ToggleMasterHdr(false); };
            _flyout.ModeSelected += delegate(ViewingModePreset p) { ApplyPreset(p, true, false); };
            _flyout.SlidersChanged += delegate(int pri, int sec, int depth, int blue, int vib)
            {
                _state.PrimaryBrightness = pri;
                _state.SecondaryBrightness = sec;
                _state.BlackDepth = depth;
                _state.AntiBlue = blue;
                _state.Vibrance = vib;
                _state.UseCustomBrightness = true;
                _state.ActivePresetName = _state.HdrEnabled ? "Custom HDR" : "Custom SDR";
                SyncAllUi();
                _engine.QueueLutPreviewAsync(_state.HdrEnabled, pri, sec, depth, blue);
                _debounceTimer.Stop();
                _debounceTimer.Start();
            };
            _flyout.ResetModeRequested += delegate
            {
                ViewingModePreset def = ViewingModePreset.FindByIdOrName(_state.HdrEnabled ? "HDR_CINEMA" : "OLED_NATURAL");
                if (def != null) ApplyPreset(def, false, false);
            };
            _flyout.BlackoutToggleRequested += delegate { ToggleBlackout(); };
            _flyout.MonitorsOffRequested += delegate { TriggerDpmsMonitorOff(); };
            _flyout.KeepAwakeChanged += delegate(bool on)
            {
                _state.KeepAwake = on;
                if (on) { RefreshKeepAwake(); _keepAwakeTimer.Start(); }
                else { _keepAwakeTimer.Stop(); NativeMethods.SetThreadExecutionState(NativeMethods.ES_CONTINUOUS); }
                _engine.SaveAppState(_state);
                SyncAllUi();
            };
            _flyout.CaptureBypassChanged += delegate(bool on)
            {
                _state.ExcludeFromCapture = on;
                ReapplyVeilAttributes();
                _engine.SaveAppState(_state);
                SyncAllUi();
            };
            _flyout.StartupChanged += delegate(bool on)
            {
                SetStartupEnabled(on);
                SyncAllUi();
            };
        }

        private ContextMenuStrip BuildTrayMenu()
        {
            ContextMenuStrip menu = new ContextMenuStrip();

            ToolStripMenuItem miOpen = new ToolStripMenuItem("Open LumaMode Control Center (Ctrl+Alt+L)");
            miOpen.Click += delegate { ShowFlyout(); };
            menu.Items.Add(miOpen);

            _miHdrToggle = new ToolStripMenuItem("Master HDR10 On / Off (Ctrl+Alt+H)");
            _miHdrToggle.Click += delegate { ToggleMasterHdr(false); };
            menu.Items.Add(_miHdrToggle);

            menu.Items.Add(new ToolStripSeparator());

            for (int i = 0; i < ViewingModePreset.All.Length; i++)
            {
                ViewingModePreset preset = ViewingModePreset.All[i];
                ToolStripMenuItem miMode = new ToolStripMenuItem(preset.MenuText);
                miMode.Tag = preset;
                miMode.Click += delegate(object sender, EventArgs e)
                {
                    ToolStripMenuItem item = sender as ToolStripMenuItem;
                    if (item != null && item.Tag is ViewingModePreset)
                    {
                        ApplyPreset((ViewingModePreset)item.Tag, true, false);
                    }
                };
                _modeMenuItems[preset.Name] = miMode;
                menu.Items.Add(miMode);
            }

            menu.Items.Add(new ToolStripSeparator());

            _miBlackout = new ToolStripMenuItem("Stealth Blackout Active (Ctrl+Alt+B)");
            _miBlackout.Click += delegate { ToggleBlackout(); };
            menu.Items.Add(_miBlackout);

            ToolStripMenuItem miDpms = new ToolStripMenuItem("Physical Monitors Off - DPMS (Ctrl+Alt+O)");
            miDpms.Click += delegate { TriggerDpmsMonitorOff(); };
            menu.Items.Add(miDpms);

            _miUseDdc = new ToolStripMenuItem("Hardware Backlight Control (DDC/CI)");
            _miUseDdc.Click += delegate
            {
                _state.UseDdc = !_state.UseDdc;
                _engine.SaveAppState(_state);
                SyncAllUi();
            };
            menu.Items.Add(_miUseDdc);

            _miCaptureBypass = new ToolStripMenuItem("Capture-Invisible Blackout Veil");
            _miCaptureBypass.Click += delegate
            {
                _state.ExcludeFromCapture = !_state.ExcludeFromCapture;
                ReapplyVeilAttributes();
                _engine.SaveAppState(_state);
                SyncAllUi();
            };
            menu.Items.Add(_miCaptureBypass);

            _miKeepAwake = new ToolStripMenuItem("Keep PC Awake");
            _miKeepAwake.Click += delegate
            {
                _state.KeepAwake = !_state.KeepAwake;
                if (_state.KeepAwake) { RefreshKeepAwake(); _keepAwakeTimer.Start(); }
                else { _keepAwakeTimer.Stop(); NativeMethods.SetThreadExecutionState(NativeMethods.ES_CONTINUOUS); }
                _engine.SaveAppState(_state);
                SyncAllUi();
            };
            menu.Items.Add(_miKeepAwake);

            _miStartup = new ToolStripMenuItem("Start with Windows");
            _miStartup.Click += delegate
            {
                SetStartupEnabled(!IsStartupEnabled());
                SyncAllUi();
            };
            menu.Items.Add(_miStartup);

            menu.Items.Add(new ToolStripSeparator());

            ToolStripMenuItem miRestore = new ToolStripMenuItem("Restore Monitors Now");
            miRestore.Click += delegate
            {
                if (_blackoutActive) SetBlackout(false, false);
                else ThreadPool.QueueUserWorkItem(delegate { _engine.RestoreBlackoutMonitors(false); });
            };
            menu.Items.Add(miRestore);

            ToolStripMenuItem miExit = new ToolStripMenuItem("Exit && Restore (Ctrl+Alt+Q)");
            miExit.Click += delegate { ExitAndRestore(); };
            menu.Items.Add(miExit);

            return menu;
        }

        private void RegisterAllHotkeys()
        {
            uint mod = NativeMethods.MOD_CONTROL | NativeMethods.MOD_ALT;
            _hotkeyHost.Register(HotkeyUp, mod, Keys.Up, false);
            _hotkeyHost.Register(HotkeyDown, mod, Keys.Down, false);
            _hotkeyHost.Register(HotkeyCycleMode, mod, Keys.M, true);
            _hotkeyHost.Register(HotkeyToggleHdr, mod, Keys.H, true);
            _hotkeyHost.Register(HotkeyToggleBlackout, mod, Keys.B, true);
            _hotkeyHost.Register(HotkeyDpmsOff, mod, Keys.O, true);
            _hotkeyHost.Register(HotkeyFlyout, mod, Keys.L, true);
            _hotkeyHost.Register(HotkeyExit, mod, Keys.Q, true);
        }

        private void UnregisterAllHotkeys()
        {
            _hotkeyHost.Unregister(HotkeyUp);
            _hotkeyHost.Unregister(HotkeyDown);
            _hotkeyHost.Unregister(HotkeyCycleMode);
            _hotkeyHost.Unregister(HotkeyToggleHdr);
            _hotkeyHost.Unregister(HotkeyToggleBlackout);
            _hotkeyHost.Unregister(HotkeyDpmsOff);
            _hotkeyHost.Unregister(HotkeyFlyout);
            _hotkeyHost.Unregister(HotkeyExit);
        }

        private void OnHotkeyPressed(int id)
        {
            if (id == HotkeyUp || id == HotkeyDown)
            {
                int delta = (id == HotkeyUp) ? 5 : -5;
                _state.PrimaryBrightness = Clamp(_state.PrimaryBrightness + delta, 0, 100);
                _state.SecondaryBrightness = Clamp(_state.SecondaryBrightness + delta, 0, 100);
                _state.UseCustomBrightness = true;
                _state.ActivePresetName = _state.HdrEnabled ? "Custom HDR" : "Custom SDR";
                SyncAllUi();
                _engine.QueueLutPreviewAsync(_state.HdrEnabled, _state.PrimaryBrightness, _state.SecondaryBrightness, _state.BlackDepth, _state.AntiBlue);
                ShowBrightnessToast();
                _debounceTimer.Stop();
                _debounceTimer.Start();
            }
            else if (id == HotkeyCycleMode)
            {
                int curIdx = -1;
                for (int i = 0; i < ViewingModePreset.All.Length; i++)
                {
                    if (string.Equals(ViewingModePreset.All[i].Name, _state.ActivePresetName, StringComparison.OrdinalIgnoreCase))
                    {
                        curIdx = i;
                        break;
                    }
                }
                ViewingModePreset next = ViewingModePreset.All[(curIdx + 1) % ViewingModePreset.All.Length];
                ApplyPreset(next, true, true);
            }
            else if (id == HotkeyToggleHdr)
            {
                ToggleMasterHdr(true);
            }
            else if (id == HotkeyToggleBlackout)
            {
                ToggleBlackout();
            }
            else if (id == HotkeyDpmsOff)
            {
                TriggerDpmsMonitorOff();
            }
            else if (id == HotkeyFlyout)
            {
                ToggleFlyout();
            }
            else if (id == HotkeyExit)
            {
                ExitAndRestore();
            }
        }

        private void ShowBrightnessToast()
        {
            string hdrTag = _state.HdrEnabled ? "HDR ON" : "HDR OFF";
            string priLabel = (_displays.Count > 0) ? _displays[0].FriendlyName : "Primary";
            string msg = _displays.Count > 1
                ? string.Format("{0}: {1}% | {2}: {3}% | {4} ({5})", priLabel, _state.PrimaryBrightness, _displays[1].FriendlyName, _state.SecondaryBrightness, _state.ActivePresetName, hdrTag)
                : string.Format("{0}: {1}% | {2} ({3})", priLabel, _state.PrimaryBrightness, _state.ActivePresetName, hdrTag);
            _osdPill.ShowToast(msg, _state.PrimaryBrightness, _state.HdrEnabled);
        }

        private void ToggleMasterHdr(bool showToast)
        {
            bool nextHdr = !_state.HdrEnabled;
            _state.HdrEnabled = nextHdr;
            _state.UseCustomBrightness = true;
            ViewingModePreset cur = ViewingModePreset.FindByIdOrName(_state.ActivePresetName);
            if (cur == null || cur.Hdr != nextHdr)
            {
                _state.ActivePresetName = nextHdr ? "Custom HDR" : "Custom SDR";
            }
            SyncAllUi();
            _engine.SaveAppState(_state);

            if (showToast)
            {
                string msg = nextHdr ? "HDR10 MODE: ON (Auto-Game HDR Active)" : "HDR10 MODE: OFF (Pure SDR)";
                _osdPill.ShowToast(msg, _state.PrimaryBrightness, nextHdr);
            }

            bool targetHdr = nextHdr;
            int p = _state.PrimaryBrightness;
            int s = _state.SecondaryBrightness;
            int c = _state.Contrast;
            int v = _state.Vibrance;
            int d = _state.BlackDepth;
            int b = _state.AntiBlue;
            bool uDdc = _state.UseDdc;
            bool syncAuto = _state.SyncAutoHdr;

            ThreadPool.QueueUserWorkItem(delegate
            {
                try { _engine.SetHdrAndLevelsSync(targetHdr, p, s, c, v, d, b, uDdc, syncAuto); }
                catch { }
            });
        }

        private void ApplyPreset(ViewingModePreset preset, bool saveCustom, bool showToast)
        {
            bool hdrChanged = (_state.HdrEnabled != preset.Hdr);
            _state.HdrEnabled = preset.Hdr;
            _state.PrimaryBrightness = preset.PriBri;
            _state.SecondaryBrightness = preset.SecBri;
            _state.BlackDepth = preset.BlackDepth;
            _state.AntiBlue = preset.AntiBlue;
            _state.Contrast = preset.Contrast;
            _state.Vibrance = preset.Vibrance;
            _state.ActivePresetName = preset.Name;
            _state.UseCustomBrightness = saveCustom;

            SyncAllUi();
            _engine.SaveAppState(_state);

            if (showToast)
            {
                string tag = preset.Hdr ? "HDR ON" : "HDR OFF";
                _osdPill.ShowToast(
                    string.Format("Mode: {0} | {1} | {2}%", preset.Name, tag, preset.PriBri),
                    preset.PriBri,
                    preset.Hdr);
            }

            if (hdrChanged)
            {
                bool targetHdr = preset.Hdr;
                int p = preset.PriBri;
                int s = preset.SecBri;
                int c = preset.Contrast;
                int v = preset.Vibrance;
                int d = preset.BlackDepth;
                int b = preset.AntiBlue;
                bool uDdc = _state.UseDdc;
                bool syncAuto = _state.SyncAutoHdr;

                ThreadPool.QueueUserWorkItem(delegate
                {
                    try { _engine.SetHdrAndLevelsSync(targetHdr, p, s, c, v, d, b, uDdc, syncAuto); }
                    catch { }
                });
            }
            else
            {
                _engine.QueueLutPreviewAsync(preset.Hdr, preset.PriBri, preset.SecBri, preset.BlackDepth, preset.AntiBlue);
                _engine.QueueHardwareSyncAsync(preset.Hdr, preset.PriBri, preset.SecBri, preset.Contrast, preset.Vibrance, preset.BlackDepth, preset.AntiBlue, _state.UseDdc);
            }
        }

        private void ShowFlyout()
        {
            if (_flyout != null && !_flyout.IsDisposed)
            {
                SyncAllUi();
                _flyout.ShowNearTray();
            }
        }

        private void ToggleFlyout()
        {
            if (_flyout == null || _flyout.IsDisposed) return;
            if (_flyout.Visible) _flyout.Hide();
            else ShowFlyout();
        }

        private void ToggleBlackout()
        {
            SetBlackout(!_blackoutActive, false);
        }

        private void SetBlackout(bool active, bool allowHint)
        {
            if (active == _blackoutActive)
            {
                if (active) EnsureVeilsMatchMonitors(false);
                return;
            }

            _blackoutActive = active;
            if (active)
            {
                _dpmsPending = false;
                if (_flyout != null && _flyout.Visible) _flyout.Hide();
                EnsureVeilsMatchMonitors(allowHint);
                _topMostTimer.Start();
                if (_state.UseDdc)
                {
                    ThreadPool.QueueUserWorkItem(delegate
                    {
                        try { _engine.DimAllMonitorsForBlackout(false); } catch { }
                    });
                }
            }
            else
            {
                _dpmsPending = false;
                _dpmsDelayTimer.Stop();
                _topMostTimer.Stop();
                HideAllVeils();
                if (_engine.HasPendingBlackoutRecovery())
                {
                    ThreadPool.QueueUserWorkItem(delegate
                    {
                        try { _engine.RestoreBlackoutMonitors(false); } catch { }
                    });
                }
            }

            RefreshKeepAwake();
            SyncAllUi();
        }

        private void TriggerDpmsMonitorOff()
        {
            if (!_blackoutActive)
            {
                SetBlackout(true, false);
            }
            _dpmsPending = true;
            RefreshKeepAwake();
            _dpmsDelayTimer.Stop();
            _dpmsDelayTimer.Start();
        }

        private void SendMonitorPowerOff()
        {
            _dpmsPending = true;
            RefreshKeepAwake();
            if (_state.UseDdc)
            {
                ThreadPool.QueueUserWorkItem(delegate
                {
                    try { _engine.SetMonitorsDpmPowerMode(NativeMethods.POWER_DPM_OFF); } catch { }
                });
            }
            NativeMethods.SendNotifyMessage(
                NativeMethods.HWND_BROADCAST,
                NativeMethods.WM_SYSCOMMAND,
                new IntPtr(NativeMethods.SC_MONITORPOWER),
                new IntPtr(NativeMethods.MONITOR_OFF));
        }

        private void EnsureVeilsMatchMonitors(bool allowHint)
        {
            Screen[] screens = Screen.AllScreens;
            while (_veils.Count < screens.Length) _veils.Add(new VeilWindow());
            while (_veils.Count > screens.Length)
            {
                int idx = _veils.Count - 1;
                VeilWindow extra = _veils[idx];
                _veils.RemoveAt(idx);
                extra.HideVeil();
                extra.Dispose();
            }

            byte alpha = OpacityPercentToAlpha(_opacityPercent);
            for (int i = 0; i < screens.Length; i++)
            {
                bool showHintHere = allowHint && screens[i].Primary;
                _veils[i].ShowOnBounds(screens[i].Bounds, alpha, _state.ExcludeFromCapture, showHintHere);
            }
        }

        private void ReapplyVeilAttributes()
        {
            if (!_blackoutActive) return;
            byte alpha = OpacityPercentToAlpha(_opacityPercent);
            for (int i = 0; i < _veils.Count; i++)
            {
                _veils[i].ApplyAttributes(alpha, _state.ExcludeFromCapture);
            }
        }

        private void HideAllVeils()
        {
            for (int i = 0; i < _veils.Count; i++)
            {
                _veils[i].HideVeil();
            }
        }

        private static byte OpacityPercentToAlpha(int pct)
        {
            int c = Clamp(pct, 20, 100);
            int a = (int)Math.Round(c * 255.0 / 100.0);
            return (byte)Clamp(a, 51, 255);
        }

        private static int Clamp(int v, int min, int max)
        {
            if (v < min) return min;
            if (v > max) return max;
            return v;
        }

        private void RefreshKeepAwake()
        {
            if (!_state.KeepAwake) return;
            uint flags = NativeMethods.ES_CONTINUOUS | NativeMethods.ES_SYSTEM_REQUIRED;
            if (!_dpmsPending) flags |= NativeMethods.ES_DISPLAY_REQUIRED;
            NativeMethods.SetThreadExecutionState(flags);
        }

        private void SyncAllUi()
        {
            bool startup = IsStartupEnabled();
            if (_flyout != null && !_flyout.IsDisposed)
            {
                _flyout.SyncFromState(_state, _displays, _nvApiAvailable, _blackoutActive, startup);
            }
            if (_miHdrToggle != null) _miHdrToggle.Checked = _state.HdrEnabled;
            if (_miBlackout != null) _miBlackout.Checked = _blackoutActive;
            if (_miKeepAwake != null) _miKeepAwake.Checked = _state.KeepAwake;
            if (_miCaptureBypass != null) _miCaptureBypass.Checked = _state.ExcludeFromCapture;
            if (_miUseDdc != null) _miUseDdc.Checked = _state.UseDdc;
            if (_miStartup != null) _miStartup.Checked = startup;

            foreach (KeyValuePair<string, ToolStripMenuItem> kv in _modeMenuItems)
            {
                kv.Value.Checked = string.Equals(kv.Key, _state.ActivePresetName, StringComparison.OrdinalIgnoreCase);
            }

            if (_trayIcon != null)
            {
                string status = _blackoutActive ? "Blackout ON" : _state.ActivePresetName;
                string txt = string.Format("LumaMode — {0} ({1}%)", status, _state.PrimaryBrightness);
                _trayIcon.Text = txt.Length > 63 ? txt.Substring(0, 63) : txt;
            }
        }

        private bool IsStartupEnabled()
        {
            try
            {
                using (RegistryKey key = Registry.CurrentUser.OpenSubKey(StartupRunKey, false))
                {
                    if (key == null) return false;
                    string val = key.GetValue(StartupValueName) as string;
                    return !string.IsNullOrEmpty(val) && val.IndexOf("LumaMode.exe", StringComparison.OrdinalIgnoreCase) >= 0;
                }
            }
            catch
            {
                return false;
            }
        }

        private void SetStartupEnabled(bool enable)
        {
            try
            {
                using (RegistryKey key = Registry.CurrentUser.CreateSubKey(StartupRunKey))
                {
                    if (key == null) return;
                    if (enable)
                    {
                        key.SetValue(StartupValueName, string.Format("\"{0}\" --tray", Application.ExecutablePath), RegistryValueKind.String);
                    }
                    else
                    {
                        key.DeleteValue(StartupValueName, false);
                    }
                }
            }
            catch
            {
            }
        }

        private void OnDisplaySettingsChanged(object sender, EventArgs e)
        {
            if (_hotkeyHostHandle != IntPtr.Zero)
            {
                NativeMethods.PostMessage(_hotkeyHostHandle, NativeMethods.WM_APP_DISPLAY_CHANGED, IntPtr.Zero, IntPtr.Zero);
            }
        }

        private void OnDisplayChangedUi()
        {
            if (_blackoutActive)
            {
                EnsureVeilsMatchMonitors(false);
            }
        }

        private void OnSessionEnding(object sender, SessionEndingEventArgs e)
        {
            RestoreSyncAndClearPower();
        }

        private void OnProcessExit(object sender, EventArgs e)
        {
            RestoreSyncAndClearPower();
        }

        private void RestoreSyncAndClearPower()
        {
            try
            {
                if (_engine.HasPendingBlackoutRecovery())
                {
                    _engine.RestoreBlackoutMonitors(false);
                }
            }
            catch
            {
            }
            try
            {
                NativeMethods.SetThreadExecutionState(NativeMethods.ES_CONTINUOUS);
            }
            catch
            {
            }
        }

        private void IpcListenLoop()
        {
            List<WaitHandle> list = new List<WaitHandle>();
            list.Add(_stopIpcEvent);
            list.Add(_flyoutEvent);
            list.Add(_toggleBlackoutEvent);
            list.Add(_blackoutOnEvent);
            list.Add(_dpmsOffEvent);
            list.Add(_exitRestoreEvent);
            if (_legacyShowEvent != null) list.Add(_legacyShowEvent);
            WaitHandle[] handles = list.ToArray();

            while (true)
            {
                int idx;
                try
                {
                    idx = WaitHandle.WaitAny(handles);
                }
                catch (ObjectDisposedException)
                {
                    break;
                }
                catch
                {
                    break;
                }

                if (idx == 0) break;
                if (idx == 1 || idx == 6) PostIpcCommand(IpcCmdFlyout);
                else if (idx == 2) PostIpcCommand(IpcCmdToggleBlackout);
                else if (idx == 3) PostIpcCommand(IpcCmdBlackoutOn);
                else if (idx == 4) PostIpcCommand(IpcCmdDpmsOff);
                else if (idx == 5) { PostIpcCommand(IpcCmdExitRestore); break; }
            }
        }

        private void PostIpcCommand(int cmd)
        {
            if (_hotkeyHostHandle != IntPtr.Zero)
            {
                NativeMethods.PostMessage(_hotkeyHostHandle, NativeMethods.WM_APP_IPC, new IntPtr(cmd), IntPtr.Zero);
            }
        }

        private void OnIpcCommandReceived(int cmd)
        {
            if (cmd == IpcCmdFlyout) ShowFlyout();
            else if (cmd == IpcCmdToggleBlackout) ToggleBlackout();
            else if (cmd == IpcCmdBlackoutOn) SetBlackout(true, false);
            else if (cmd == IpcCmdDpmsOff) TriggerDpmsMonitorOff();
            else if (cmd == IpcCmdExitRestore) ExitAndRestore();
        }

        public void ExitAndRestore()
        {
            if (_exiting) return;
            _exiting = true;

            if (_debounceTimer != null) _debounceTimer.Stop();
            if (_topMostTimer != null) _topMostTimer.Stop();
            if (_keepAwakeTimer != null) _keepAwakeTimer.Stop();
            if (_dpmsDelayTimer != null) _dpmsDelayTimer.Stop();
            if (_stopIpcEvent != null) { try { _stopIpcEvent.Set(); } catch { } }

            HideAllVeils();
            RestoreSyncAndClearPower();
            UnregisterAllHotkeys();

            if (_trayIcon != null) _trayIcon.Visible = false;

            ExitThread();
            Application.ExitThread();
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing && !_resourcesDisposed)
            {
                _resourcesDisposed = true;

                SystemEvents.DisplaySettingsChanged -= OnDisplaySettingsChanged;
                SystemEvents.SessionEnding -= OnSessionEnding;
                AppDomain.CurrentDomain.ProcessExit -= OnProcessExit;

                if (_stopIpcEvent != null) { try { _stopIpcEvent.Set(); } catch { } }
                if (_ipcThread != null && _ipcThread.IsAlive) { try { _ipcThread.Join(300); } catch { } }
                _ipcThread = null;

                for (int i = 0; i < _veils.Count; i++) _veils[i].Dispose();
                _veils.Clear();

                if (_flyout != null) { _flyout.Dispose(); _flyout = null; }
                if (_osdPill != null) { _osdPill.Dispose(); _osdPill = null; }
                if (_debounceTimer != null) { _debounceTimer.Dispose(); _debounceTimer = null; }
                if (_topMostTimer != null) { _topMostTimer.Dispose(); _topMostTimer = null; }
                if (_keepAwakeTimer != null) { _keepAwakeTimer.Dispose(); _keepAwakeTimer = null; }
                if (_dpmsDelayTimer != null) { _dpmsDelayTimer.Dispose(); _dpmsDelayTimer = null; }

                _hotkeyHostHandle = IntPtr.Zero;
                if (_hotkeyHost != null) { _hotkeyHost.Dispose(); _hotkeyHost = null; }

                if (_trayIcon != null)
                {
                    ContextMenuStrip cms = _trayIcon.ContextMenuStrip;
                    _trayIcon.Visible = false;
                    _trayIcon.ContextMenuStrip = null;
                    if (cms != null) cms.Dispose();
                    _trayIcon.Dispose();
                    _trayIcon = null;
                }
                if (_appIcon != null) { _appIcon.Dispose(); _appIcon = null; }

                if (_flyoutEvent != null) { _flyoutEvent.Close(); _flyoutEvent = null; }
                if (_toggleBlackoutEvent != null) { _toggleBlackoutEvent.Close(); _toggleBlackoutEvent = null; }
                if (_blackoutOnEvent != null) { _blackoutOnEvent.Close(); _blackoutOnEvent = null; }
                if (_dpmsOffEvent != null) { _dpmsOffEvent.Close(); _dpmsOffEvent = null; }
                if (_exitRestoreEvent != null) { _exitRestoreEvent.Close(); _exitRestoreEvent = null; }
                if (_legacyShowEvent != null) { _legacyShowEvent.Close(); _legacyShowEvent = null; }
                if (_stopIpcEvent != null) { _stopIpcEvent.Close(); _stopIpcEvent = null; }
            }
            base.Dispose(disposing);
        }

        public static Icon LoadOrCreateAppIcon()
        {
            try
            {
                Icon exeIcon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
                if (exeIcon != null) return exeIcon;
            }
            catch
            {
            }

            using (Bitmap bmp = new Bitmap(32, 32))
            using (Graphics g = Graphics.FromImage(bmp))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.Clear(Color.FromArgb(13, 16, 23));
                using (Brush sun = new SolidBrush(Color.FromArgb(245, 184, 65)))
                {
                    g.FillEllipse(sun, 6, 6, 20, 20);
                }
                using (Brush cut = new SolidBrush(Color.FromArgb(13, 16, 23)))
                {
                    g.FillEllipse(cut, 13, 4, 15, 15);
                }
                IntPtr hIcon = bmp.GetHicon();
                try
                {
                    using (Icon tmp = Icon.FromHandle(hIcon))
                    {
                        return (Icon)tmp.Clone();
                    }
                }
                finally
                {
                    NativeMethods.DestroyIcon(hIcon);
                }
            }
        }
    }
}
