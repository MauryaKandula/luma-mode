using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace LumaMode
{
    internal sealed class OsdPillForm : Form
    {
        private readonly System.Windows.Forms.Timer _hideTimer;
        private string _caption = string.Empty;
        private int _percent = 68;
        private bool _hdrActive;

        public OsdPillForm()
        {
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.Manual;
            ShowInTaskbar = false;
            TopMost = true;
            Size = new Size(464, 62);
            BackColor = Color.FromArgb(13, 16, 23);
            DoubleBuffered = true;

            _hideTimer = new System.Windows.Forms.Timer();
            _hideTimer.Interval = 1600;
            _hideTimer.Tick += delegate
            {
                _hideTimer.Stop();
                if (IsHandleCreated && !IsDisposed)
                {
                    NativeMethods.ShowWindow(Handle, NativeMethods.SW_HIDE);
                }
            };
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

        public void ShowToast(string caption, int percent, bool hdrActive)
        {
            _caption = caption ?? string.Empty;
            _percent = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
            _hdrActive = hdrActive;

            if (!IsHandleCreated)
            {
                CreateHandle();
            }

            Rectangle wa = Screen.PrimaryScreen.WorkingArea;
            int x = wa.Left + (wa.Width - Width) / 2;
            int y = wa.Bottom - Height - 28;

            NativeMethods.ShowWindow(Handle, NativeMethods.SW_SHOWNOACTIVATE);
            NativeMethods.SetWindowPos(
                Handle,
                NativeMethods.HWND_TOPMOST,
                x, y, Width, Height,
                NativeMethods.SWP_NOACTIVATE | NativeMethods.SWP_SHOWWINDOW);

            Invalidate();
            Update();

            _hideTimer.Stop();
            _hideTimer.Start();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            e.Graphics.Clear(Color.FromArgb(13, 16, 23));

            Color accent = _hdrActive ? Color.FromArgb(245, 184, 65) : Color.FromArgb(56, 189, 248);
            using (Pen border = new Pen(Color.FromArgb(62, 72, 92), 1))
            {
                e.Graphics.DrawRectangle(border, 0, 0, Width - 1, Height - 1);
            }

            using (Font f = new Font("Segoe UI Semibold", 9.5f))
            using (Brush textBrush = new SolidBrush(Color.FromArgb(242, 245, 250)))
            {
                e.Graphics.DrawString(_caption, f, textBrush, 16f, 11f);
            }

            Rectangle track = new Rectangle(16, 40, Width - 32, 8);
            using (Brush trackBg = new SolidBrush(Color.FromArgb(28, 34, 48)))
            {
                e.Graphics.FillRectangle(trackBg, track);
            }

            int fillW = (int)Math.Round(track.Width * (_percent / 100.0));
            if (fillW > 0)
            {
                using (Brush fillBrush = new SolidBrush(accent))
                {
                    e.Graphics.FillRectangle(fillBrush, track.X, track.Y, fillW, track.Height);
                }
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing && _hideTimer != null)
            {
                _hideTimer.Stop();
                _hideTimer.Dispose();
            }
            base.Dispose(disposing);
        }
    }
}
