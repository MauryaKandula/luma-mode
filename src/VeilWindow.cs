using System;
using System.Drawing;
using System.Windows.Forms;

namespace LumaMode
{
    internal sealed class VeilWindow : Form
    {
        private bool _hintVisible;
        private readonly System.Windows.Forms.Timer _hintTimer;
        private bool _captureExcluded;
        private byte _alpha = 255;

        public VeilWindow()
        {
            FormBorderStyle = FormBorderStyle.None;
            ShowInTaskbar = false;
            StartPosition = FormStartPosition.Manual;
            BackColor = Color.Black;
            TopMost = true;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.Opaque, true);

            _hintTimer = new System.Windows.Forms.Timer();
            _hintTimer.Interval = 2500;
            _hintTimer.Tick += delegate
            {
                _hintTimer.Stop();
                if (_hintVisible)
                {
                    _hintVisible = false;
                    Invalidate();
                }
            };
        }

        public bool CaptureExcluded
        {
            get { return _captureExcluded; }
        }

        public byte CurrentAlpha
        {
            get { return _alpha; }
        }

        protected override bool ShowWithoutActivation
        {
            get { return true; }
        }

        protected override CreateParams CreateParams
        {
            get
            {
                CreateParams cp = base.CreateParams;
                cp.Style = unchecked((int)NativeMethods.WS_POPUP);
                cp.ExStyle |= unchecked((int)(
                    NativeMethods.WS_EX_TOPMOST |
                    NativeMethods.WS_EX_LAYERED |
                    NativeMethods.WS_EX_TRANSPARENT |
                    NativeMethods.WS_EX_NOACTIVATE |
                    NativeMethods.WS_EX_TOOLWINDOW));
                return cp;
            }
        }

        protected override void WndProc(ref Message m)
        {
            if (m.Msg == NativeMethods.WM_MOUSEACTIVATE)
            {
                m.Result = new IntPtr(NativeMethods.MA_NOACTIVATE);
                return;
            }
            if (m.Msg == NativeMethods.WM_NCHITTEST)
            {
                m.Result = new IntPtr(NativeMethods.HTTRANSPARENT);
                return;
            }
            base.WndProc(ref m);
        }

        public void ShowOnBounds(Rectangle bounds, byte alpha, bool excludeFromCapture, bool showHint)
        {
            if (!IsHandleCreated)
            {
                CreateHandle();
            }

            _alpha = alpha;
            _hintVisible = showHint;
            _hintTimer.Stop();
            if (showHint)
            {
                _hintTimer.Start();
            }

            ApplyAttributes(alpha, excludeFromCapture);
            NativeMethods.ShowWindow(Handle, NativeMethods.SW_SHOWNOACTIVATE);
            NativeMethods.SetWindowPos(
                Handle,
                NativeMethods.HWND_TOPMOST,
                bounds.Left,
                bounds.Top,
                bounds.Width,
                bounds.Height,
                NativeMethods.SWP_NOACTIVATE | NativeMethods.SWP_SHOWWINDOW);

            Invalidate();
            Update();
        }

        public void ApplyAttributes(byte alpha, bool excludeFromCapture)
        {
            _alpha = alpha;
            if (!IsHandleCreated)
            {
                return;
            }
            NativeMethods.SetLayeredWindowAttributes(Handle, 0, alpha, NativeMethods.LWA_ALPHA);
            bool affOk = NativeMethods.SetWindowDisplayAffinity(
                Handle,
                excludeFromCapture ? NativeMethods.WDA_EXCLUDEFROMCAPTURE : NativeMethods.WDA_NONE);
            _captureExcluded = excludeFromCapture && affOk;
        }

        public void EnsureTopMostWithoutFocus()
        {
            if (!IsHandleCreated || IsDisposed)
            {
                return;
            }
            NativeMethods.SetWindowPos(
                Handle,
                NativeMethods.HWND_TOPMOST,
                0, 0, 0, 0,
                NativeMethods.SWP_NOMOVE | NativeMethods.SWP_NOSIZE | NativeMethods.SWP_NOACTIVATE);
        }

        public void HideVeil()
        {
            _hintTimer.Stop();
            _hintVisible = false;
            if (IsHandleCreated && !IsDisposed)
            {
                NativeMethods.ShowWindow(Handle, NativeMethods.SW_HIDE);
            }
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            e.Graphics.Clear(Color.Black);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.Clear(Color.Black);
            if (_hintVisible)
            {
                const string hint = "LumaMode Stealth Blackout  |  PC Awake  |  Ctrl+Alt+B Toggle  |  Ctrl+Alt+O Monitor Off  |  Ctrl+Alt+Q Exit";
                using (Font f = new Font("Segoe UI", 9.5f, FontStyle.Regular))
                using (Brush b = new SolidBrush(Color.FromArgb(46, 46, 46)))
                {
                    SizeF sz = e.Graphics.MeasureString(hint, f);
                    float x = (ClientSize.Width - sz.Width) / 2.0f;
                    float y = Math.Max(12.0f, ClientSize.Height - 54.0f);
                    e.Graphics.DrawString(hint, f, b, x, y);
                }
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing && _hintTimer != null)
            {
                _hintTimer.Stop();
                _hintTimer.Dispose();
            }
            base.Dispose(disposing);
        }
    }
}
