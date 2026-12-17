#include "LumaMode.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace LumaMode {

namespace {

// Colors matching dark obsidian + amber + cyan theme
static constexpr COLORREF kBgDark       = RGB(13, 16, 23);
static constexpr COLORREF kBgPanel      = RGB(22, 27, 38);
static constexpr COLORREF kBgHdrActive  = RGB(58, 42, 18);
static constexpr COLORREF kBgModeHdr    = RGB(52, 42, 22);
static constexpr COLORREF kBgModeSdr    = RGB(20, 46, 66);
static constexpr COLORREF kBgBlackout   = RGB(56, 28, 86);
static constexpr COLORREF kFgWhite      = RGB(242, 245, 250);
static constexpr COLORREF kFgMuted      = RGB(160, 170, 188);
static constexpr COLORREF kFgSubtle     = RGB(130, 142, 162);
static constexpr COLORREF kAccentAmber  = RGB(245, 184, 65);
static constexpr COLORREF kAccentCyan   = RGB(56, 189, 248);
static constexpr COLORREF kAccentViolet = RGB(192, 132, 252);
static constexpr COLORREF kFgActiveText = RGB(255, 226, 138);
static constexpr COLORREF kFgSdrActive  = RGB(186, 230, 253);
static constexpr COLORREF kBorderIdle   = RGB(52, 60, 78);
static constexpr COLORREF kBorderFrame  = RGB(58, 68, 88);
static constexpr COLORREF kTrackBg      = RGB(30, 37, 52);

HFONT CreateUiFont(int ptHeight, int weight, const wchar_t* face = L"Segoe UI") {
    return CreateFontW(-ptHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

void FillSolidRectColor(HDC hdc, const RECT& r, COLORREF clr) {
    HBRUSH br = CreateSolidBrush(clr);
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

void FrameRectColor(HDC hdc, const RECT& r, COLORREF clr) {
    HBRUSH br = CreateSolidBrush(clr);
    FrameRect(hdc, &r, br);
    DeleteObject(br);
}

void DrawTextBox(HDC hdc, const wchar_t* text, RECT r, UINT fmt, HFONT font, COLORREF clr) {
    HFONT oldF = reinterpret_cast<HFONT>(SelectObject(hdc, font));
    SetTextColor(hdc, clr);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, text, -1, &r, fmt);
    SelectObject(hdc, oldF);
}

// ---------------------------------------------------------------------------
// VeilWindow (Stealth Blackout)
// ---------------------------------------------------------------------------
struct VeilData {
    bool showHint = false;
};

LRESULT CALLBACK VeilWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* data = reinterpret_cast<VeilData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_TIMER:
        if (wp == 1 && data) {
            KillTimer(hwnd, 1);
            data->showHint = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillSolidRectColor(hdc, rc, RGB(0, 0, 0));
        if (data && data->showHint) {
            HFONT f = CreateUiFont(13, FW_NORMAL);
            RECT tr{ 0, std::max(12L, rc.bottom - 54L), rc.right, rc.bottom - 20L };
            DrawTextBox(hdc,
                L"LumaMode Stealth Blackout  |  PC Awake  |  Ctrl+Alt+B Toggle  |  Ctrl+Alt+O Monitor Off  |  Ctrl+Alt+Q Exit",
                tr, DT_CENTER | DT_SINGLELINE | DT_VCENTER, f, RGB(46, 46, 46));
            DeleteObject(f);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCDESTROY:
        delete data;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// OsdPillWindow (Focus-Free Floating Toast)
// ---------------------------------------------------------------------------
struct OsdData {
    std::wstring caption;
    int percent = 68;
    bool hdrActive = true;
};

LRESULT CALLBACK OsdWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* data = reinterpret_cast<OsdData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_TIMER:
        if (wp == 1) {
            KillTimer(hwnd, 1);
            DestroyWindow(hwnd);
            TrimProcessMemory();
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        HDC memDc = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
        HGDIOBJ oldBmp = SelectObject(memDc, memBmp);

        FillSolidRectColor(memDc, rc, kBgDark);
        FrameRectColor(memDc, rc, RGB(62, 72, 92));

        if (data) {
            COLORREF accent = data->hdrActive ? kAccentAmber : kAccentCyan;
            HFONT f = CreateUiFont(13, FW_SEMIBOLD);
            RECT tr{ 16, 10, w - 16, 32 };
            DrawTextBox(memDc, data->caption.c_str(), tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, f, kFgWhite);
            DeleteObject(f);

            RECT track{ 16, 40, w - 16, 48 };
            FillSolidRectColor(memDc, track, kTrackBg);

            int pct = std::max(0, std::min(100, data->percent));
            int fillW = static_cast<int>(std::lround((track.right - track.left) * (pct / 100.0)));
            if (fillW > 0) {
                RECT fill{ track.left, track.top, track.left + fillW, track.bottom };
                FillSolidRectColor(memDc, fill, accent);
            }
        }

        BitBlt(hdc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
        SelectObject(memDc, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCDESTROY:
        delete data;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// FlyoutWindow (Control Center)
// ---------------------------------------------------------------------------
struct FlyoutData {
    AppState state;
    std::vector<DisplaySnapshot> displays;
    bool nvApiAvail = false;
    bool blackoutActive = false;
    bool startupEnabled = false;
    FlyoutCallbacks cb;
    bool suppressDeactivate = false;
    int dragSlider = -1;
};

static const RECT kCloseRect      = { 418, 10, 444, 34 };
static const RECT kHdrBtnRect     = { 18, 46, 438, 80 };
static const RECT kBlackoutRect   = { 18, 468, 182, 502 };
static const RECT kMonOffRect     = { 188, 468, 370, 502 };
static const RECT kResetRect      = { 376, 468, 438, 502 };
static const RECT kChkAwakeRect   = { 18, 514, 136, 536 };
static const RECT kChkCaptureRect = { 142, 514, 276, 536 };
static const RECT kChkStartupRect = { 282, 514, 438, 536 };

RECT GetModeBtnRect(int idx) {
    int col = idx % 4;
    int row = idx / 4;
    int bx = 18 + col * 106;
    int by = 90 + row * 44;
    return RECT{ bx, by, bx + 100, by + 38 };
}

RECT GetSliderHitRect(int sIdx) {
    int y = 186 + sIdx * 54 + 18;
    return RECT{ 18, y, 438, y + 24 };
}

int SliderMin(int sIdx) { return (sIdx == 4) ? 48 : 0; }
int SliderMax(int sIdx) {
    if (sIdx == 2) return 35;
    if (sIdx == 3) return 25;
    if (sIdx == 4) return 65;
    return 100;
}

int GetSliderVal(const FlyoutData* d, int sIdx) {
    switch (sIdx) {
    case 0: return d->state.primaryBrightness;
    case 1: return d->state.secondaryBrightness;
    case 2: return d->state.blackDepth;
    case 3: return d->state.antiBlue;
    case 4: return d->state.vibrance;
    default: return 0;
    }
}

void SetSliderVal(FlyoutData* d, int sIdx, int val) {
    int mn = SliderMin(sIdx);
    int mx = SliderMax(sIdx);
    val = std::max(mn, std::min(mx, val));
    switch (sIdx) {
    case 0: d->state.primaryBrightness = val; break;
    case 1: d->state.secondaryBrightness = val; break;
    case 2: d->state.blackDepth = val; break;
    case 3: d->state.antiBlue = val; break;
    case 4: d->state.vibrance = val; break;
    }
}

bool IsSliderEnabled(const FlyoutData* d, int sIdx) {
    if (sIdx == 1) return d->displays.size() > 1;
    if (sIdx == 4) return d->nvApiAvail;
    return true;
}

void DrawFlyoutToDC(HDC hdc, int w, int h, const FlyoutData* d) {
    RECT full{ 0, 0, w, h };
    FillSolidRectColor(hdc, full, kBgDark);
    FrameRectColor(hdc, full, kBorderFrame);

    HFONT fTitle = CreateUiFont(17, FW_BOLD);
    HFONT fVer   = CreateUiFont(12, FW_BOLD, L"Consolas");
    HFONT fSemi  = CreateUiFont(12, FW_SEMIBOLD);
    HFONT fMode  = CreateUiFont(11, FW_NORMAL);
    HFONT fLbl   = CreateUiFont(12, FW_NORMAL);
    HFONT fMono  = CreateUiFont(11, FW_NORMAL, L"Consolas");

    // Header
    DrawTextBox(hdc, L"LumaMode", RECT{ 18, 12, 125, 36 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, fTitle, kFgWhite);
    DrawTextBox(hdc, L"v2.1", RECT{ 122, 14, 165, 36 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, fVer, kAccentCyan);
    DrawTextBox(hdc, d->state.activePresetName.c_str(), RECT{ 170, 13, 412, 35 }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, fSemi, kAccentAmber);
    DrawTextBox(hdc, L"X", kCloseRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE, fSemi, kFgMuted);

    // Master HDR button
    bool hdrSup = (!d->displays.empty() && d->displays[0].hdrSupported);
    const wchar_t* hdrText = !hdrSup
        ? L"HDR10: Not Reported by Primary Panel (SDR Active)"
        : (d->state.hdrEnabled ? L"HDR10 + Auto-Game HDR: ON   (Click or Ctrl+Alt+H)" : L"HDR10: OFF  (Pure SDR Mode — Click or Ctrl+Alt+H)");
    FillSolidRectColor(hdc, kHdrBtnRect, (hdrSup && d->state.hdrEnabled) ? kBgHdrActive : kBgPanel);
    FrameRectColor(hdc, kHdrBtnRect, (hdrSup && d->state.hdrEnabled) ? kAccentAmber : kBorderIdle);
    DrawTextBox(hdc, hdrText, kHdrBtnRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE, fSemi,
        !hdrSup ? kFgMuted : (d->state.hdrEnabled ? kFgActiveText : kFgWhite));

    // 8 Viewing Modes
    int modeCount = 0;
    const ViewingModePreset* presets = GetAllPresets(modeCount);
    for (int i = 0; i < modeCount; ++i) {
        RECT r = GetModeBtnRect(i);
        bool active = (_wcsicmp(presets[i].name, d->state.activePresetName.c_str()) == 0);
        COLORREF bg = active ? (presets[i].hdr ? kBgModeHdr : kBgModeSdr) : kBgPanel;
        COLORREF bd = active ? (presets[i].hdr ? kAccentAmber : kAccentCyan) : kBorderIdle;
        COLORREF fg = active ? (presets[i].hdr ? kFgActiveText : kFgSdrActive) : kFgWhite;
        FillSolidRectColor(hdc, r, bg);
        FrameRectColor(hdc, r, bd);

        std::wstring label = std::wstring(presets[i].line1) + L"\n" + presets[i].line2;
        RECT tr{ r.left + 4, r.top + 4, r.right - 4, r.bottom - 4 };
        DrawTextBox(hdc, label.c_str(), tr, DT_CENTER | DT_VCENTER, fMode, fg);
    }

    // 5 Sliders
    wchar_t capBuf[5][128] = {};
    if (!d->displays.empty()) {
        double hz0 = d->displays[0].refreshHz > 0 ? d->displays[0].refreshHz : 60.0;
        _snwprintf_s(capBuf[0], _TRUNCATE, L"%s (%.0fHz) — Brightness", d->displays[0].friendlyName.c_str(), hz0);
    } else {
        wcscpy_s(capBuf[0], L"Primary Display — Brightness");
    }
    if (d->displays.size() > 1) {
        double hz1 = d->displays[1].refreshHz > 0 ? d->displays[1].refreshHz : 60.0;
        _snwprintf_s(capBuf[1], _TRUNCATE, L"%s (%.0fHz) — Secondary Brightness", d->displays[1].friendlyName.c_str(), hz1);
    } else {
        wcscpy_s(capBuf[1], L"Secondary Display — (Single Monitor Active)");
    }
    wcscpy_s(capBuf[2], L"Black Depth / Shadow Toe");
    wcscpy_s(capBuf[3], L"Warmth / Anti-Blue Filter");
    wcscpy_s(capBuf[4], d->nvApiAvail ? L"Color Saturation (NVAPI Vibrance | 50% Native)" : L"Color Saturation (NVIDIA GPU Required)");

    const COLORREF sliderAccents[5] = { kAccentAmber, kAccentCyan, kAccentAmber, kAccentAmber, kAccentCyan };
    for (int s = 0; s < 5; ++s) {
        int y = 186 + s * 54;
        bool en = IsSliderEnabled(d, s);
        int val = GetSliderVal(d, s);
        int mn = SliderMin(s);
        int mx = SliderMax(s);
        COLORREF acc = en ? sliderAccents[s] : RGB(80, 90, 108);

        DrawTextBox(hdc, capBuf[s], RECT{ 18, y, 374, y + 18 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, fLbl, kFgMuted);
        wchar_t valTxt[16] = {};
        _snwprintf_s(valTxt, _TRUNCATE, L"%d%%", val);
        DrawTextBox(hdc, valTxt, RECT{ 376, y, 438, y + 18 }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE, fSemi, acc);

        int trackL = 26, trackR = 430, trackY = y + 27, trackH = 6;
        int trackW = trackR - trackL;
        FillSolidRectColor(hdc, RECT{ trackL, trackY, trackR, trackY + trackH }, kTrackBg);

        double ratio = (mx > mn) ? static_cast<double>(val - mn) / (mx - mn) : 0.0;
        ratio = std::max(0.0, std::min(1.0, ratio));
        int fillW = static_cast<int>(std::lround(trackW * ratio));
        if (fillW > 0) {
            FillSolidRectColor(hdc, RECT{ trackL, trackY, trackL + fillW, trackY + trackH }, acc);
        }

        int cx = trackL + fillW;
        int cy = trackY + trackH / 2;
        int rad = 7;
        HBRUSH tb = CreateSolidBrush(en ? RGB(255, 255, 255) : RGB(140, 150, 165));
        HPEN tp = CreatePen(PS_SOLID, 2, acc);
        HGDIOBJ oldB = SelectObject(hdc, tb);
        HGDIOBJ oldP = SelectObject(hdc, tp);
        Ellipse(hdc, cx - rad, cy - rad, cx + rad, cy + rad);
        SelectObject(hdc, oldB);
        SelectObject(hdc, oldP);
        DeleteObject(tb);
        DeleteObject(tp);
    }

    // Action Bar
    FillSolidRectColor(hdc, kBlackoutRect, d->blackoutActive ? kBgBlackout : RGB(24, 30, 44));
    FrameRectColor(hdc, kBlackoutRect, d->blackoutActive ? kAccentViolet : kBorderIdle);
    DrawTextBox(hdc, d->blackoutActive ? L"Blackout: ON (Ctrl+Alt+B)" : L"Blackout (Ctrl+Alt+B)",
        kBlackoutRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE, fSemi, kFgWhite);

    FillSolidRectColor(hdc, kMonOffRect, RGB(24, 30, 44));
    FrameRectColor(hdc, kMonOffRect, kBorderIdle);
    DrawTextBox(hdc, L"Monitors Off (Ctrl+Alt+O)", kMonOffRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE, fSemi, kFgWhite);

    FillSolidRectColor(hdc, kResetRect, kBgPanel);
    FrameRectColor(hdc, kResetRect, kBorderIdle);
    DrawTextBox(hdc, L"Reset", kResetRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE, fSemi, kFgWhite);

    // Checkboxes
    auto drawChk = [&](const RECT& r, bool checked, const wchar_t* label) {
        RECT box{ r.left, r.top + 4, r.left + 14, r.top + 18 };
        FillSolidRectColor(hdc, box, checked ? kAccentCyan : kBgPanel);
        FrameRectColor(hdc, box, checked ? kAccentCyan : kBorderIdle);
        if (checked) {
            HPEN p = CreatePen(PS_SOLID, 2, kBgDark);
            HGDIOBJ oldP = SelectObject(hdc, p);
            MoveToEx(hdc, box.left + 3, box.top + 7, nullptr);
            LineTo(hdc, box.left + 6, box.top + 10);
            LineTo(hdc, box.left + 11, box.top + 4);
            SelectObject(hdc, oldP);
            DeleteObject(p);
        }
        DrawTextBox(hdc, label, RECT{ r.left + 20, r.top, r.right, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, fLbl, kFgMuted);
    };
    drawChk(kChkAwakeRect, d->state.keepAwake, L"Keep PC Awake");
    drawChk(kChkCaptureRect, d->state.excludeFromCapture, L"Capture-Safe Veil");
    drawChk(kChkStartupRect, d->startupEnabled, L"Start with Windows");

    // Hotkey Legend
    DrawTextBox(hdc,
        L"Ctrl+Alt+L Flyout  |  Ctrl+Alt+H HDR  |  Ctrl+Alt+M Modes\nCtrl+Alt+Up/Down +/-5%  |  Ctrl+Alt+B Blackout  |  Ctrl+Alt+Q Exit",
        RECT{ 18, 548, 438, 594 }, DT_LEFT | DT_TOP, fMono, kFgSubtle);

    DeleteObject(fTitle);
    DeleteObject(fVer);
    DeleteObject(fSemi);
    DeleteObject(fMode);
    DeleteObject(fLbl);
    DeleteObject(fMono);
}

void UpdateSliderFromMouseX(HWND hwnd, FlyoutData* d, int sIdx, int mouseX) {
    if (!IsSliderEnabled(d, sIdx)) return;
    int trackL = 26, trackR = 430;
    double ratio = static_cast<double>(mouseX - trackL) / (trackR - trackL);
    ratio = std::max(0.0, std::min(1.0, ratio));
    int mn = SliderMin(sIdx);
    int mx = SliderMax(sIdx);
    int val = mn + static_cast<int>(std::lround(ratio * (mx - mn)));
    if (val != GetSliderVal(d, sIdx)) {
        SetSliderVal(d, sIdx, val);
        d->state.useCustomBrightness = true;
        d->state.activePresetName = d->state.hdrEnabled ? L"Custom HDR" : L"Custom SDR";
        InvalidateRect(hwnd, nullptr, FALSE);
        if (d->cb.onSlidersChanged) {
            d->cb.onSlidersChanged(d->cb.ctx,
                d->state.primaryBrightness,
                d->state.secondaryBrightness,
                d->state.blackDepth,
                d->state.antiBlue,
                d->state.vibrance);
        }
    }
}

LRESULT CALLBACK FlyoutWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* d = reinterpret_cast<FlyoutData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && d && !d->suppressDeactivate) {
            if (d->cb.onClosed) d->cb.onClosed(d->cb.ctx);
            DestroyWindow(hwnd);
            TrimProcessMemory();
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && d) {
            if (d->cb.onClosed) d->cb.onClosed(d->cb.ctx);
            DestroyWindow(hwnd);
            TrimProcessMemory();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (!d) break;
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        if (PtInRect(&kCloseRect, pt)) {
            if (d->cb.onClosed) d->cb.onClosed(d->cb.ctx);
            DestroyWindow(hwnd);
            TrimProcessMemory();
            return 0;
        }
        if (PtInRect(&kHdrBtnRect, pt)) {
            if (d->cb.onToggleHdr) d->cb.onToggleHdr(d->cb.ctx);
            return 0;
        }
        int modeCount = 0;
        const ViewingModePreset* presets = GetAllPresets(modeCount);
        for (int i = 0; i < modeCount; ++i) {
            RECT r = GetModeBtnRect(i);
            if (PtInRect(&r, pt)) {
                if (d->cb.onSelectMode) d->cb.onSelectMode(d->cb.ctx, &presets[i]);
                return 0;
            }
        }
        for (int s = 0; s < 5; ++s) {
            RECT r = GetSliderHitRect(s);
            if (PtInRect(&r, pt) && IsSliderEnabled(d, s)) {
                d->dragSlider = s;
                SetCapture(hwnd);
                UpdateSliderFromMouseX(hwnd, d, s, pt.x);
                return 0;
            }
        }
        if (PtInRect(&kBlackoutRect, pt)) {
            if (d->cb.onToggleBlackout) d->cb.onToggleBlackout(d->cb.ctx);
            return 0;
        }
        if (PtInRect(&kMonOffRect, pt)) {
            if (d->cb.onMonitorsOff) d->cb.onMonitorsOff(d->cb.ctx);
            return 0;
        }
        if (PtInRect(&kResetRect, pt)) {
            if (d->cb.onResetMode) d->cb.onResetMode(d->cb.ctx);
            return 0;
        }
        if (PtInRect(&kChkAwakeRect, pt)) {
            d->state.keepAwake = !d->state.keepAwake;
            InvalidateRect(hwnd, nullptr, FALSE);
            if (d->cb.onToggleKeepAwake) d->cb.onToggleKeepAwake(d->cb.ctx, d->state.keepAwake);
            return 0;
        }
        if (PtInRect(&kChkCaptureRect, pt)) {
            d->state.excludeFromCapture = !d->state.excludeFromCapture;
            InvalidateRect(hwnd, nullptr, FALSE);
            if (d->cb.onToggleCaptureBypass) d->cb.onToggleCaptureBypass(d->cb.ctx, d->state.excludeFromCapture);
            return 0;
        }
        if (PtInRect(&kChkStartupRect, pt)) {
            d->startupEnabled = !d->startupEnabled;
            InvalidateRect(hwnd, nullptr, FALSE);
            if (d->cb.onToggleStartup) d->cb.onToggleStartup(d->cb.ctx, d->startupEnabled);
            return 0;
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (d && d->dragSlider >= 0) {
            UpdateSliderFromMouseX(hwnd, d, d->dragSlider, static_cast<short>(LOWORD(lp)));
        }
        return 0;
    case WM_LBUTTONUP:
        if (d && d->dragSlider >= 0) {
            d->dragSlider = -1;
            ReleaseCapture();
        }
        return 0;
    case WM_MOUSEWHEEL: {
        if (!d) break;
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        ScreenToClient(hwnd, &pt);
        int delta = (GET_WHEEL_DELTA_WPARAM(wp) > 0) ? 2 : -2;
        for (int s = 0; s < 5; ++s) {
            RECT r = GetSliderHitRect(s);
            if (PtInRect(&r, pt) && IsSliderEnabled(d, s)) {
                int next = GetSliderVal(d, s) + delta;
                SetSliderVal(d, s, next);
                d->state.useCustomBrightness = true;
                d->state.activePresetName = d->state.hdrEnabled ? L"Custom HDR" : L"Custom SDR";
                InvalidateRect(hwnd, nullptr, FALSE);
                if (d->cb.onSlidersChanged) {
                    d->cb.onSlidersChanged(d->cb.ctx,
                        d->state.primaryBrightness,
                        d->state.secondaryBrightness,
                        d->state.blackDepth,
                        d->state.antiBlue,
                        d->state.vibrance);
                }
                break;
            }
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        HDC memDc = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
        HGDIOBJ oldBmp = SelectObject(memDc, memBmp);
        if (d) DrawFlyoutToDC(memDc, w, h, d);
        BitBlt(hdc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
        SelectObject(memDc, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCDESTROY:
        delete d;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Screensaver Preview & Config Windows
// ---------------------------------------------------------------------------
LRESULT CALLBACK PreviewWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_TIMER && wp == 1) {
        HWND parent = reinterpret_cast<HWND>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (parent && !IsWindow(parent)) {
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
        }
        return 0;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillSolidRectColor(hdc, rc, kBgDark);
        HFONT f = CreateUiFont(13, FW_BOLD);
        DrawTextBox(hdc, L"LumaMode", rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, f, kAccentAmber);
        DeleteObject(f);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

struct ConfigData {
    std::wstring summary;
};

LRESULT CALLBACK ConfigWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* d = reinterpret_cast<ConfigData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_COMMAND:
        if (LOWORD(wp) == 1) {
            DestroyWindow(hwnd);
            PostQuitMessage(0);
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        PostQuitMessage(0);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillSolidRectColor(hdc, rc, kBgDark);
        HFONT fT = CreateUiFont(16, FW_BOLD);
        HFONT fB = CreateUiFont(12, FW_NORMAL, L"Consolas");
        DrawTextBox(hdc, L"LumaMode v2.1.0 — Display Control & Screensaver", RECT{ 18, 14, rc.right - 18, 42 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, fT, kAccentAmber);
        if (d) {
            DrawTextBox(hdc, d->summary.c_str(), RECT{ 18, 52, rc.right - 18, rc.bottom - 56 }, DT_LEFT | DT_TOP, fB, kFgWhite);
        }
        DeleteObject(fT);
        DeleteObject(fB);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCDESTROY:
        delete d;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void RegisterUiWindowClasses(HINSTANCE hInst, HICON appIcon) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hIcon = appIcon;
    wc.hIconSm = appIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);

    wc.lpfnWndProc = VeilWndProc;
    wc.lpszClassName = kVeilClassName;
    RegisterClassExW(&wc);

    wc.lpfnWndProc = OsdWndProc;
    wc.lpszClassName = kOsdClassName;
    RegisterClassExW(&wc);

    wc.lpfnWndProc = FlyoutWndProc;
    wc.lpszClassName = kFlyoutClassName;
    RegisterClassExW(&wc);

    wc.lpfnWndProc = PreviewWndProc;
    wc.lpszClassName = kPreviewClassName;
    RegisterClassExW(&wc);

    wc.lpfnWndProc = ConfigWndProc;
    wc.lpszClassName = kConfigClassName;
    RegisterClassExW(&wc);
}

HWND CreateVeilWindow(HINSTANCE hInst, const RECT& bounds, BYTE alpha, bool excludeCapture, bool showHint) {
    auto* data = new VeilData();
    data->showHint = showHint;
    DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    HWND hwnd = CreateWindowExW(
        exStyle, kVeilClassName, L"", WS_POPUP,
        bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
        nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        delete data;
        return nullptr;
    }
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(data));
    SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA);
    SetWindowDisplayAffinity(hwnd, excludeCapture ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    SetWindowPos(hwnd, HWND_TOPMOST, bounds.left, bounds.top,
        bounds.right - bounds.left, bounds.bottom - bounds.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (showHint) SetTimer(hwnd, 1, 2500, nullptr);
    return hwnd;
}

HWND CreateOrUpdateOsdPill(HINSTANCE hInst, HWND existing, const std::wstring& caption, int percent, bool hdrActive) {
    HWND hwnd = existing;
    if (!hwnd || !IsWindow(hwnd)) {
        auto* data = new OsdData();
        data->caption = caption;
        data->percent = percent;
        data->hdrActive = hdrActive;
        DWORD ex = WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
        hwnd = CreateWindowExW(ex, kOsdClassName, L"", WS_POPUP, 0, 0, 464, 62, nullptr, nullptr, hInst, nullptr);
        if (!hwnd) {
            delete data;
            return nullptr;
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(data));
    } else {
        auto* data = reinterpret_cast<OsdData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (data) {
            data->caption = caption;
            data->percent = percent;
            data->hdrActive = hdrActive;
        }
    }

    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - 464) / 2;
    int y = wa.bottom - 62 - 28;
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, 464, 62, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(hwnd, nullptr, FALSE);
    SetTimer(hwnd, 1, 1600, nullptr);
    return hwnd;
}

HWND CreateFlyoutWindow(
    HINSTANCE hInst,
    const AppState& state,
    const std::vector<DisplaySnapshot>& displays,
    bool nvApiAvail,
    bool blackoutActive,
    bool startupEnabled,
    const FlyoutCallbacks& cb,
    bool showAndActivate) {
    auto* data = new FlyoutData();
    data->state = state;
    data->displays = displays;
    data->nvApiAvail = nvApiAvail;
    data->blackoutActive = blackoutActive;
    data->startupEnabled = startupEnabled;
    data->cb = cb;

    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int w = 456, h = 618;
    int x = wa.right - w - 12;
    int y = wa.bottom - h - 12;

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kFlyoutClassName, L"LumaMode", WS_POPUP,
        x, y, w, h, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        delete data;
        return nullptr;
    }
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(data));
    if (showAndActivate) {
        ShowWindow(hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(hwnd);
    }
    return hwnd;
}

void UpdateFlyoutWindow(
    HWND hwnd,
    const AppState& state,
    const std::vector<DisplaySnapshot>& displays,
    bool nvApiAvail,
    bool blackoutActive,
    bool startupEnabled) {
    if (!hwnd || !IsWindow(hwnd)) return;
    auto* d = reinterpret_cast<FlyoutData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!d) return;
    d->state = state;
    d->displays = displays;
    d->nvApiAvail = nvApiAvail;
    d->blackoutActive = blackoutActive;
    d->startupEnabled = startupEnabled;
    InvalidateRect(hwnd, nullptr, FALSE);
}

bool RenderFlyoutPreviewPng(
    HINSTANCE,
    const AppState& state,
    const std::vector<DisplaySnapshot>& displays,
    bool nvApiAvail,
    const std::wstring& outPath) {
    const int w = 456, h = 618;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);
    if (!dib) {
        if (memDc) DeleteDC(memDc);
        return false;
    }

    HGDIOBJ oldBmp = SelectObject(memDc, dib);
    FlyoutData data;
    data.state = state;
    data.displays = displays;
    data.nvApiAvail = nvApiAvail;
    data.blackoutActive = false;
    data.startupEnabled = true;
    DrawFlyoutToDC(memDc, w, h, &data);
    SelectObject(memDc, oldBmp);
    DeleteDC(memDc);

    // Dynamically load gdiplus.dll ONLY for CLI PNG export (never loaded in idle tray)
    bool saved = false;
    HMODULE gdiplus = LoadLibraryW(L"gdiplus.dll");
    if (gdiplus) {
        struct GdiplusStartupInput {
            UINT32 GdiplusVersion;
            void* DebugEventCallback;
            BOOL SuppressBackgroundThread;
            BOOL SuppressExternalCodecs;
        };
        typedef int (WINAPI* GdiplusStartupFn)(ULONG_PTR*, const GdiplusStartupInput*, void*);
        typedef void (WINAPI* GdiplusShutdownFn)(ULONG_PTR);
        typedef int (WINAPI* GdipCreateBitmapFromHBITMAPFn)(HBITMAP, HPALETTE, void**);
        typedef int (WINAPI* GdipSaveImageToFileFn)(void*, const wchar_t*, const CLSID*, const void*);
        typedef int (WINAPI* GdipDisposeImageFn)(void*);

        auto fnStartup = reinterpret_cast<GdiplusStartupFn>(GetProcAddress(gdiplus, "GdiplusStartup"));
        auto fnShutdown = reinterpret_cast<GdiplusShutdownFn>(GetProcAddress(gdiplus, "GdiplusShutdown"));
        auto fnFromBmp = reinterpret_cast<GdipCreateBitmapFromHBITMAPFn>(GetProcAddress(gdiplus, "GdipCreateBitmapFromHBITMAP"));
        auto fnSave = reinterpret_cast<GdipSaveImageToFileFn>(GetProcAddress(gdiplus, "GdipSaveImageToFile"));
        auto fnDispose = reinterpret_cast<GdipDisposeImageFn>(GetProcAddress(gdiplus, "GdipDisposeImage"));

        if (fnStartup && fnShutdown && fnFromBmp && fnSave && fnDispose) {
            ULONG_PTR token = 0;
            GdiplusStartupInput input{ 1, nullptr, FALSE, FALSE };
            if (fnStartup(&token, &input, nullptr) == 0) {
                void* gpBmp = nullptr;
                if (fnFromBmp(dib, nullptr, &gpBmp) == 0 && gpBmp) {
                    static const CLSID kPngClsid = { 0x557CF406, 0x1A04, 0x11D3, { 0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E } };
                    saved = (fnSave(gpBmp, outPath.c_str(), &kPngClsid, nullptr) == 0);
                    fnDispose(gpBmp);
                }
                fnShutdown(token);
            }
        }
        FreeLibrary(gdiplus);
    }

    DeleteObject(dib);
    return saved;
}

int RunPreviewLoop(HINSTANCE hInst, HWND parentHwnd) {
    if (!parentHwnd || !IsWindow(parentHwnd)) return 0;
    RECT rc{};
    GetClientRect(parentHwnd, &rc);
    HWND hwnd = CreateWindowExW(
        0, kPreviewClassName, L"", WS_CHILD | WS_VISIBLE,
        0, 0, std::max(1L, rc.right - rc.left), std::max(1L, rc.bottom - rc.top),
        parentHwnd, nullptr, hInst, nullptr);
    if (!hwnd) return 0;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(parentHwnd));
    SetTimer(hwnd, 1, 500, nullptr);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

int RunConfigDialog(HINSTANCE hInst, DisplayEngine& engine) {
    auto displays = engine.ProbeDisplays();
    std::wstring summary =
        L"GLOBAL HOTKEYS:\n"
        L"  Ctrl + Alt + L         Toggle Control Center\n"
        L"  Ctrl + Alt + M         Cycle 8 Viewing Modes\n"
        L"  Ctrl + Alt + H         Toggle Master HDR10\n"
        L"  Ctrl + Alt + Up/Down   Brightness +/-5%\n"
        L"  Ctrl + Alt + B         Stealth Blackout\n"
        L"  Ctrl + Alt + O         Monitors Off (DPMS + DDC/CI)\n"
        L"  Ctrl + Alt + Q         Exit & Restore\n\n"
        L"DETECTED DISPLAYS:\n";
    for (const auto& d : displays) {
        wchar_t line[256] = {};
        _snwprintf_s(line, _TRUNCATE, L"  %s (%s)%s  %ldx%ld @ %.0fHz | HDR=%s | DDC=%lu%%\n",
            d.friendlyName.c_str(),
            d.deviceName.c_str(),
            d.isPrimary ? L" [Primary]" : L"",
            d.bounds.right - d.bounds.left,
            d.bounds.bottom - d.bounds.top,
            d.refreshHz > 0 ? d.refreshHz : 60.0,
            d.hdrSupported ? (d.hdrActive ? L"ON" : L"OFF") : L"N/A",
            d.ddcSupported ? d.currentBrightness : 0ul);
        summary += line;
    }

    auto* data = new ConfigData{ summary };
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, kConfigClassName, L"LumaMode v2.1 — Settings",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 540, 390, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        delete data;
        return 1;
    }
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(data));
    CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        420, 306, 92, 30, hwnd, reinterpret_cast<HMENU>(1), hInst, nullptr);
    InvalidateRect(hwnd, nullptr, TRUE);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

} // namespace LumaMode
