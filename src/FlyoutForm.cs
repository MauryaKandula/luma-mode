using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Windows.Forms;

namespace LumaMode
{
    internal sealed class SleekSlider : Control
    {
        private int _minimum;
        private int _maximum = 100;
        private int _value = 50;
        private Color _accentColor = Color.FromArgb(245, 184, 65);
        private bool _dragging;

        public event EventHandler ValueChanged;

        public SleekSlider()
        {
            SetStyle(
                ControlStyles.AllPaintingInWmPaint |
                ControlStyles.UserPaint |
                ControlStyles.OptimizedDoubleBuffer |
                ControlStyles.ResizeRedraw,
                true);
            Size = new Size(416, 22);
            Cursor = Cursors.Hand;
        }

        public int Minimum
        {
            get { return _minimum; }
            set { _minimum = value; Invalidate(); }
        }

        public int Maximum
        {
            get { return _maximum; }
            set { _maximum = value; Invalidate(); }
        }

        public int Value
        {
            get { return _value; }
            set
            {
                int clamped = Clamp(value);
                if (clamped != _value)
                {
                    _value = clamped;
                    Invalidate();
                    EventHandler h = ValueChanged;
                    if (h != null) h(this, EventArgs.Empty);
                }
            }
        }

        public void SetValueSilent(int value)
        {
            _value = Clamp(value);
            Invalidate();
        }

        public Color AccentColor
        {
            get { return _accentColor; }
            set { _accentColor = value; Invalidate(); }
        }

        private int Clamp(int v)
        {
            if (v < _minimum) return _minimum;
            if (v > _maximum) return _maximum;
            return v;
        }

        private void UpdateFromMouseX(int x)
        {
            int pad = 8;
            int trackW = Math.Max(1, Width - pad * 2);
            double ratio = (double)(x - pad) / trackW;
            if (ratio < 0.0) ratio = 0.0;
            if (ratio > 1.0) ratio = 1.0;
            Value = _minimum + (int)Math.Round(ratio * (_maximum - _minimum));
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (!Enabled || e.Button != MouseButtons.Left) return;
            _dragging = true;
            Capture = true;
            UpdateFromMouseX(e.X);
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            if (_dragging && Enabled)
            {
                UpdateFromMouseX(e.X);
            }
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            base.OnMouseUp(e);
            if (_dragging)
            {
                _dragging = false;
                Capture = false;
            }
        }

        protected override void OnMouseWheel(MouseEventArgs e)
        {
            base.OnMouseWheel(e);
            if (!Enabled) return;
            int step = e.Delta > 0 ? 2 : -2;
            Value = _value + step;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            e.Graphics.Clear(BackColor);

            int pad = 8;
            int trackH = 6;
            int trackY = (Height - trackH) / 2;
            int trackW = Math.Max(1, Width - pad * 2);

            double ratio = (_maximum > _minimum) ? (double)(_value - _minimum) / (_maximum - _minimum) : 0.0;
            if (ratio < 0.0) ratio = 0.0;
            if (ratio > 1.0) ratio = 1.0;

            Color trackColor = Color.FromArgb(30, 37, 52);
            Color fillColor = Enabled ? _accentColor : Color.FromArgb(80, 90, 108);

            using (Brush tb = new SolidBrush(trackColor))
            {
                e.Graphics.FillRectangle(tb, pad, trackY, trackW, trackH);
            }

            int fillW = (int)Math.Round(trackW * ratio);
            if (fillW > 0)
            {
                using (Brush fb = new SolidBrush(fillColor))
                {
                    e.Graphics.FillRectangle(fb, pad, trackY, fillW, trackH);
                }
            }

            int thumbD = 14;
            int thumbX = pad + fillW - thumbD / 2;
            int thumbY = (Height - thumbD) / 2;
            using (Brush thumbBrush = new SolidBrush(Enabled ? Color.White : Color.FromArgb(140, 150, 165)))
            using (Pen thumbPen = new Pen(fillColor, 2f))
            {
                e.Graphics.FillEllipse(thumbBrush, thumbX, thumbY, thumbD, thumbD);
                e.Graphics.DrawEllipse(thumbPen, thumbX, thumbY, thumbD, thumbD);
            }
        }
    }

    internal sealed class FlyoutForm : Form
    {
        private static readonly Color BgDark = Color.FromArgb(13, 16, 23);
        private static readonly Color BgPanel = Color.FromArgb(22, 27, 38);
        private static readonly Color BgModeActive = Color.FromArgb(52, 42, 22);
        private static readonly Color BgHdrActive = Color.FromArgb(58, 42, 18);
        private static readonly Color FgWhite = Color.FromArgb(242, 245, 250);
        private static readonly Color FgMuted = Color.FromArgb(160, 170, 188);
        private static readonly Color AccentAmber = Color.FromArgb(245, 184, 65);
        private static readonly Color AccentCyan = Color.FromArgb(56, 189, 248);
        private static readonly Color FgActiveText = Color.FromArgb(255, 226, 138);
        private static readonly Color BorderIdle = Color.FromArgb(52, 60, 78);

        private readonly Label _lblActiveMode;
        private readonly Button _btnHdrMaster;
        private readonly List<Button> _modeButtons = new List<Button>();

        private readonly Label _lblPriCaption;
        private readonly Label _lblPriVal;
        private readonly SleekSlider _sliderPri;

        private readonly Label _lblSecCaption;
        private readonly Label _lblSecVal;
        private readonly SleekSlider _sliderSec;

        private readonly Label _lblDepthVal;
        private readonly SleekSlider _sliderDepth;

        private readonly Label _lblBlueVal;
        private readonly SleekSlider _sliderBlue;

        private readonly Label _lblVibCaption;
        private readonly Label _lblVibVal;
        private readonly SleekSlider _sliderVib;

        private readonly Button _btnBlackout;
        private readonly CheckBox _chkKeepAwake;
        private readonly CheckBox _chkCaptureBypass;
        private readonly CheckBox _chkStartup;

        private bool _suppressEvents;
        public bool SuppressDeactivateHide;

        public event Action MasterHdrToggleRequested;
        public event Action<ViewingModePreset> ModeSelected;
        public event Action<int, int, int, int, int> SlidersChanged;
        public event Action ResetModeRequested;
        public event Action BlackoutToggleRequested;
        public event Action MonitorsOffRequested;
        public event Action<bool> KeepAwakeChanged;
        public event Action<bool> CaptureBypassChanged;
        public event Action<bool> StartupChanged;

        public FlyoutForm(Icon appIcon)
        {
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.Manual;
            ShowInTaskbar = false;
            TopMost = true;
            Size = new Size(456, 618);
            BackColor = BgDark;
            ForeColor = FgWhite;
            DoubleBuffered = true;
            if (appIcon != null)
            {
                Icon = appIcon;
            }

            Paint += delegate(object s, PaintEventArgs e)
            {
                using (Pen p = new Pen(Color.FromArgb(58, 68, 88), 1))
                {
                    e.Graphics.DrawRectangle(p, 0, 0, Width - 1, Height - 1);
                }
            };

            Deactivate += delegate
            {
                if (!SuppressDeactivateHide)
                {
                    Hide();
                }
            };

            // Header
            Label lblTitle = new Label();
            lblTitle.Text = "LumaMode";
            lblTitle.Location = new Point(18, 13);
            lblTitle.Size = new Size(120, 24);
            lblTitle.Font = new Font("Segoe UI", 12.5f, FontStyle.Bold);
            lblTitle.ForeColor = FgWhite;
            Controls.Add(lblTitle);

            Label lblVer = new Label();
            lblVer.Text = "v2.0";
            lblVer.Location = new Point(122, 17);
            lblVer.Size = new Size(42, 18);
            lblVer.Font = new Font("Consolas", 8.5f, FontStyle.Bold);
            lblVer.ForeColor = AccentCyan;
            Controls.Add(lblVer);

            _lblActiveMode = new Label();
            _lblActiveMode.Text = "HDR Cinema / Game";
            _lblActiveMode.Location = new Point(176, 15);
            _lblActiveMode.Size = new Size(236, 20);
            _lblActiveMode.Font = new Font("Segoe UI Semibold", 8.8f);
            _lblActiveMode.ForeColor = AccentAmber;
            _lblActiveMode.TextAlign = ContentAlignment.MiddleRight;
            Controls.Add(_lblActiveMode);

            Button btnClose = new Button();
            btnClose.Text = "X";
            btnClose.Location = new Point(418, 11);
            btnClose.Size = new Size(26, 24);
            btnClose.FlatStyle = FlatStyle.Flat;
            btnClose.FlatAppearance.BorderSize = 0;
            btnClose.BackColor = BgDark;
            btnClose.ForeColor = FgMuted;
            btnClose.Font = new Font("Segoe UI", 9f, FontStyle.Bold);
            btnClose.Click += delegate { Hide(); };
            Controls.Add(btnClose);

            // Master HDR Button
            _btnHdrMaster = new Button();
            _btnHdrMaster.Location = new Point(18, 46);
            _btnHdrMaster.Size = new Size(420, 34);
            _btnHdrMaster.FlatStyle = FlatStyle.Flat;
            _btnHdrMaster.FlatAppearance.BorderSize = 1;
            _btnHdrMaster.Font = new Font("Segoe UI Semibold", 9.3f);
            _btnHdrMaster.Cursor = Cursors.Hand;
            _btnHdrMaster.Click += delegate
            {
                Action h = MasterHdrToggleRequested;
                if (h != null) h();
            };
            Controls.Add(_btnHdrMaster);

            // 8 Viewing Mode Buttons (4x2 Grid)
            Font modeFont = new Font("Segoe UI", 8.0f, FontStyle.Regular);
            for (int i = 0; i < ViewingModePreset.All.Length; i++)
            {
                ViewingModePreset preset = ViewingModePreset.All[i];
                int col = i % 4;
                int row = i / 4;
                int bx = 18 + col * 106;
                int by = 90 + row * 44;

                Button b = new Button();
                b.Location = new Point(bx, by);
                b.Size = new Size(100, 38);
                b.Text = preset.ShortLine1 + Environment.NewLine + preset.ShortLine2;
                b.Tag = preset;
                b.FlatStyle = FlatStyle.Flat;
                b.FlatAppearance.BorderSize = 1;
                b.FlatAppearance.BorderColor = BorderIdle;
                b.BackColor = BgPanel;
                b.ForeColor = FgWhite;
                b.Font = modeFont;
                b.Cursor = Cursors.Hand;
                b.Click += delegate(object sender, EventArgs e)
                {
                    Button clicked = sender as Button;
                    if (clicked != null && clicked.Tag is ViewingModePreset)
                    {
                        Action<ViewingModePreset> h = ModeSelected;
                        if (h != null) h((ViewingModePreset)clicked.Tag);
                    }
                };
                Controls.Add(b);
                _modeButtons.Add(b);
            }

            // 5 Custom Sleek Sliders
            int sy = 186;
            CreateSliderSection(sy, "Primary Display Brightness (HDR White / LED)", 0, 100, 68, AccentAmber, out _lblPriCaption, out _lblPriVal, out _sliderPri);
            sy += 54;
            CreateSliderSection(sy, "Secondary Display Brightness (Hybrid LUT + LED)", 0, 100, 50, AccentCyan, out _lblSecCaption, out _lblSecVal, out _sliderSec);
            sy += 54;
            Label unusedDepthCap;
            CreateSliderSection(sy, "Black Depth / Shadow Toe", 0, 35, 12, AccentAmber, out unusedDepthCap, out _lblDepthVal, out _sliderDepth);
            sy += 54;
            Label unusedBlueCap;
            CreateSliderSection(sy, "Warmth / Anti-Blue Filter", 0, 25, 6, AccentAmber, out unusedBlueCap, out _lblBlueVal, out _sliderBlue);
            sy += 54;
            CreateSliderSection(sy, "Color Saturation (NVAPI Vibrance | 50% Native)", 48, 65, 51, AccentCyan, out _lblVibCaption, out _lblVibVal, out _sliderVib);

            EventHandler onSliderChanged = delegate
            {
                if (_suppressEvents) return;
                _lblPriVal.Text = string.Format("{0}%", _sliderPri.Value);
                _lblSecVal.Text = string.Format("{0}%", _sliderSec.Value);
                _lblDepthVal.Text = string.Format("{0}%", _sliderDepth.Value);
                _lblBlueVal.Text = string.Format("{0}%", _sliderBlue.Value);
                _lblVibVal.Text = string.Format("{0}%", _sliderVib.Value);
                Action<int, int, int, int, int> h = SlidersChanged;
                if (h != null)
                {
                    h(_sliderPri.Value, _sliderSec.Value, _sliderDepth.Value, _sliderBlue.Value, _sliderVib.Value);
                }
            };
            _sliderPri.ValueChanged += onSliderChanged;
            _sliderSec.ValueChanged += onSliderChanged;
            _sliderDepth.ValueChanged += onSliderChanged;
            _sliderBlue.ValueChanged += onSliderChanged;
            _sliderVib.ValueChanged += onSliderChanged;

            // Stealth & Power Bar
            int barY = 468;
            _btnBlackout = new Button();
            _btnBlackout.Text = "Blackout (Ctrl+Alt+B)";
            _btnBlackout.Location = new Point(18, barY);
            _btnBlackout.Size = new Size(164, 34);
            _btnBlackout.FlatStyle = FlatStyle.Flat;
            _btnBlackout.FlatAppearance.BorderSize = 1;
            _btnBlackout.FlatAppearance.BorderColor = BorderIdle;
            _btnBlackout.BackColor = Color.FromArgb(24, 30, 44);
            _btnBlackout.ForeColor = FgWhite;
            _btnBlackout.Font = new Font("Segoe UI Semibold", 8.2f);
            _btnBlackout.Cursor = Cursors.Hand;
            _btnBlackout.Click += delegate
            {
                Action h = BlackoutToggleRequested;
                if (h != null) h();
            };
            Controls.Add(_btnBlackout);

            Button btnMonitorsOff = new Button();
            btnMonitorsOff.Text = "Monitors Off (Ctrl+Alt+O)";
            btnMonitorsOff.Location = new Point(188, barY);
            btnMonitorsOff.Size = new Size(182, 34);
            btnMonitorsOff.FlatStyle = FlatStyle.Flat;
            btnMonitorsOff.FlatAppearance.BorderSize = 1;
            btnMonitorsOff.FlatAppearance.BorderColor = BorderIdle;
            btnMonitorsOff.BackColor = Color.FromArgb(24, 30, 44);
            btnMonitorsOff.ForeColor = FgWhite;
            btnMonitorsOff.Font = new Font("Segoe UI Semibold", 8.2f);
            btnMonitorsOff.Cursor = Cursors.Hand;
            btnMonitorsOff.Click += delegate
            {
                Action h = MonitorsOffRequested;
                if (h != null) h();
            };
            Controls.Add(btnMonitorsOff);

            Button btnReset = new Button();
            btnReset.Text = "Reset";
            btnReset.Location = new Point(376, barY);
            btnReset.Size = new Size(62, 34);
            btnReset.FlatStyle = FlatStyle.Flat;
            btnReset.FlatAppearance.BorderSize = 1;
            btnReset.FlatAppearance.BorderColor = BorderIdle;
            btnReset.BackColor = BgPanel;
            btnReset.ForeColor = FgWhite;
            btnReset.Font = new Font("Segoe UI Semibold", 8.3f);
            btnReset.Cursor = Cursors.Hand;
            btnReset.Click += delegate
            {
                Action h = ResetModeRequested;
                if (h != null) h();
            };
            Controls.Add(btnReset);

            // Checkboxes row
            int chkY = 514;
            Font chkFont = new Font("Segoe UI", 8.2f);
            _chkKeepAwake = CreateCheckBox("Keep PC Awake", 18, chkY, 118, chkFont);
            _chkKeepAwake.CheckedChanged += delegate
            {
                if (_suppressEvents) return;
                Action<bool> h = KeepAwakeChanged;
                if (h != null) h(_chkKeepAwake.Checked);
            };

            _chkCaptureBypass = CreateCheckBox("Capture-Safe Veil", 142, chkY, 134, chkFont);
            _chkCaptureBypass.CheckedChanged += delegate
            {
                if (_suppressEvents) return;
                Action<bool> h = CaptureBypassChanged;
                if (h != null) h(_chkCaptureBypass.Checked);
            };

            _chkStartup = CreateCheckBox("Start with Windows", 282, chkY, 156, chkFont);
            _chkStartup.CheckedChanged += delegate
            {
                if (_suppressEvents) return;
                Action<bool> h = StartupChanged;
                if (h != null) h(_chkStartup.Checked);
            };

            // Footer Hotkey Legend
            Label lblLegend = new Label();
            lblLegend.Text = "Ctrl+Alt+L Flyout  |  Ctrl+Alt+H HDR  |  Ctrl+Alt+M Modes\nCtrl+Alt+Up/Down +/-5%  |  Ctrl+Alt+B Blackout  |  Ctrl+Alt+Q Exit";
            lblLegend.Location = new Point(18, 548);
            lblLegend.Size = new Size(420, 40);
            lblLegend.ForeColor = Color.FromArgb(130, 142, 162);
            lblLegend.Font = new Font("Consolas", 7.8f);
            Controls.Add(lblLegend);
        }

        private void CreateSliderSection(
            int y, string caption, int min, int max, int initial, Color accent,
            out Label capLabel, out Label valLabel, out SleekSlider slider)
        {
            capLabel = new Label();
            capLabel.Text = caption;
            capLabel.Location = new Point(18, y);
            capLabel.Size = new Size(354, 18);
            capLabel.ForeColor = FgMuted;
            capLabel.Font = new Font("Segoe UI", 8.8f);
            Controls.Add(capLabel);

            valLabel = new Label();
            valLabel.Text = string.Format("{0}%", initial);
            valLabel.Location = new Point(376, y);
            valLabel.Size = new Size(62, 18);
            valLabel.ForeColor = accent;
            valLabel.Font = new Font("Segoe UI Semibold", 9.2f);
            valLabel.TextAlign = ContentAlignment.MiddleRight;
            Controls.Add(valLabel);

            slider = new SleekSlider();
            slider.Location = new Point(18, y + 20);
            slider.Size = new Size(420, 22);
            slider.BackColor = BgDark;
            slider.Minimum = min;
            slider.Maximum = max;
            slider.AccentColor = accent;
            slider.SetValueSilent(initial);
            Controls.Add(slider);
        }

        private CheckBox CreateCheckBox(string text, int x, int y, int width, Font font)
        {
            CheckBox cb = new CheckBox();
            cb.Text = text;
            cb.Location = new Point(x, y);
            cb.Size = new Size(width, 22);
            cb.ForeColor = FgMuted;
            cb.BackColor = BgDark;
            cb.Font = font;
            Controls.Add(cb);
            return cb;
        }

        public void SyncFromState(
            AppState state,
            List<DisplaySnapshot> displays,
            bool nvApiAvailable,
            bool blackoutActive,
            bool startupEnabled)
        {
            _suppressEvents = true;
            try
            {
                bool hdrSupportedAny = false;
                string priName = "Primary Display";
                string secName = "Secondary Display";
                bool hasSecondary = false;

                if (displays != null && displays.Count > 0)
                {
                    priName = string.Format("{0} ({1:F0}Hz)", displays[0].FriendlyName, displays[0].RefreshHz > 0 ? displays[0].RefreshHz : 60.0);
                    hdrSupportedAny = displays[0].HdrSupported;
                    if (displays.Count > 1)
                    {
                        hasSecondary = true;
                        secName = string.Format("{0} ({1:F0}Hz)", displays[1].FriendlyName, displays[1].RefreshHz > 0 ? displays[1].RefreshHz : 60.0);
                    }
                }

                _lblPriCaption.Text = string.Format("{0} — Brightness", priName);
                _lblSecCaption.Text = hasSecondary
                    ? string.Format("{0} — Secondary Brightness", secName)
                    : "Secondary Display — (Single Monitor Active)";
                _sliderSec.Enabled = hasSecondary;

                _lblVibCaption.Text = nvApiAvailable
                    ? "Color Saturation (NVAPI Vibrance | 50% Native)"
                    : "Color Saturation (NVIDIA GPU Required)";
                _sliderVib.Enabled = nvApiAvailable;

                _sliderPri.SetValueSilent(state.PrimaryBrightness);
                _lblPriVal.Text = string.Format("{0}%", state.PrimaryBrightness);

                _sliderSec.SetValueSilent(state.SecondaryBrightness);
                _lblSecVal.Text = string.Format("{0}%", state.SecondaryBrightness);

                _sliderDepth.SetValueSilent(state.BlackDepth);
                _lblDepthVal.Text = string.Format("{0}%", state.BlackDepth);

                _sliderBlue.SetValueSilent(state.AntiBlue);
                _lblBlueVal.Text = string.Format("{0}%", state.AntiBlue);

                _sliderVib.SetValueSilent(state.Vibrance);
                _lblVibVal.Text = string.Format("{0}%", state.Vibrance);

                _lblActiveMode.Text = state.ActivePresetName;

                if (!hdrSupportedAny)
                {
                    _btnHdrMaster.Text = "HDR10: Not Reported by Primary Panel (SDR Active)";
                    _btnHdrMaster.BackColor = BgPanel;
                    _btnHdrMaster.FlatAppearance.BorderColor = BorderIdle;
                    _btnHdrMaster.ForeColor = FgMuted;
                }
                else if (state.HdrEnabled)
                {
                    _btnHdrMaster.Text = "HDR10 + Auto-Game HDR: ON   (Click or Ctrl+Alt+H)";
                    _btnHdrMaster.BackColor = BgHdrActive;
                    _btnHdrMaster.FlatAppearance.BorderColor = AccentAmber;
                    _btnHdrMaster.ForeColor = FgActiveText;
                }
                else
                {
                    _btnHdrMaster.Text = "HDR10: OFF  (Pure SDR Mode — Click or Ctrl+Alt+H)";
                    _btnHdrMaster.BackColor = BgPanel;
                    _btnHdrMaster.FlatAppearance.BorderColor = BorderIdle;
                    _btnHdrMaster.ForeColor = FgWhite;
                }

                for (int i = 0; i < _modeButtons.Count; i++)
                {
                    Button b = _modeButtons[i];
                    ViewingModePreset p = b.Tag as ViewingModePreset;
                    bool isActive = (p != null && string.Equals(p.Name, state.ActivePresetName, StringComparison.OrdinalIgnoreCase));
                    if (isActive)
                    {
                        b.BackColor = p.Hdr ? BgModeActive : Color.FromArgb(20, 46, 66);
                        b.FlatAppearance.BorderColor = p.Hdr ? AccentAmber : AccentCyan;
                        b.ForeColor = p.Hdr ? FgActiveText : Color.FromArgb(186, 230, 253);
                    }
                    else
                    {
                        b.BackColor = BgPanel;
                        b.FlatAppearance.BorderColor = BorderIdle;
                        b.ForeColor = FgWhite;
                    }
                }

                _btnBlackout.BackColor = blackoutActive ? Color.FromArgb(56, 28, 86) : Color.FromArgb(24, 30, 44);
                _btnBlackout.FlatAppearance.BorderColor = blackoutActive ? Color.FromArgb(192, 132, 252) : BorderIdle;
                _btnBlackout.Text = blackoutActive ? "Blackout: ON (Ctrl+Alt+B)" : "Blackout (Ctrl+Alt+B)";

                _chkKeepAwake.Checked = state.KeepAwake;
                _chkCaptureBypass.Checked = state.ExcludeFromCapture;
                _chkStartup.Checked = startupEnabled;
            }
            finally
            {
                _suppressEvents = false;
            }
        }

        public void ShowNearTray()
        {
            Rectangle wa = Screen.PrimaryScreen.WorkingArea;
            Location = new Point(wa.Right - Width - 12, wa.Bottom - Height - 12);
            Show();
            Activate();
        }

        public void RenderPreviewPng(string outputPath)
        {
            string dir = Path.GetDirectoryName(outputPath);
            if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir))
            {
                Directory.CreateDirectory(dir);
            }
            SuppressDeactivateHide = true;
            Point origLoc = Location;
            try
            {
                Location = new Point(-10000, -10000);
                if (!IsHandleCreated) CreateHandle();
                NativeMethods.ShowWindow(Handle, NativeMethods.SW_SHOWNOACTIVATE);
                Application.DoEvents();
                using (Bitmap bmp = new Bitmap(Width, Height, PixelFormat.Format32bppArgb))
                {
                    DrawToBitmap(bmp, new Rectangle(0, 0, Width, Height));
                    bmp.Save(outputPath, ImageFormat.Png);
                }
                Hide();
            }
            finally
            {
                Location = origLoc;
                SuppressDeactivateHide = false;
            }
        }
    }
}
