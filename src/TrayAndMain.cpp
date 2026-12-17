#include "LumaMode.h"
#include "resource.h"

#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace LumaMode {

void WriteStdoutUtf8(const std::string& text) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD ft = hOut ? GetFileType(hOut) : FILE_TYPE_UNKNOWN;
    if (ft == FILE_TYPE_UNKNOWN) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        }
    }
    if (hOut && hOut != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(hOut, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    }
}

namespace {

static constexpr UINT_PTR kTimerDebounce = 1;
static constexpr UINT_PTR kTimerTopMost = 2;
static constexpr UINT_PTR kTimerKeepAwake = 3;
static constexpr UINT_PTR kTimerDpmsDelay = 4;
static constexpr UINT_PTR kTimerTrayRetry = 5;

static constexpr int kHkUp = 1;
static constexpr int kHkDown = 2;
static constexpr int kHkCycleMode = 3;
static constexpr int kHkToggleHdr = 4;
static constexpr int kHkToggleBlackout = 5;
static constexpr int kHkDpmsOff = 6;
static constexpr int kHkFlyout = 7;
static constexpr int kHkExit = 8;

static constexpr UINT kMenuOpenFlyout = 1001;
static constexpr UINT kMenuToggleHdr = 1002;
static constexpr UINT kMenuModeBase = 1100; // 1100..1107
static constexpr UINT kMenuBlackout = 1010;
static constexpr UINT kMenuMonitorsOff = 1011;
static constexpr UINT kMenuUseDdc = 1012;
static constexpr UINT kMenuCaptureBypass = 1013;
static constexpr UINT kMenuKeepAwake = 1014;
static constexpr UINT kMenuStartup = 1015;
static constexpr UINT kMenuRestoreNow = 1016;
static constexpr UINT kMenuExit = 1017;

static constexpr const wchar_t* kRunRegPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static constexpr const wchar_t* kRunValName = L"UltimateDisplayBrightnessTray";

bool EqualsInsensitive(const wchar_t* a, const wchar_t* b) {
    return a && b && _wcsicmp(a, b) == 0;
}

bool StartsWithInsensitive(const std::wstring& s, const wchar_t* prefix) {
    size_t len = wcslen(prefix);
    return s.size() >= len && _wcsnicmp(s.c_str(), prefix, len) == 0;
}

std::wstring GetExePath() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return (n > 0) ? std::wstring(buf, n) : std::wstring();
}

bool IsStartupEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) return false;
    wchar_t val[MAX_PATH * 2] = {};
    DWORD sz = sizeof(val);
    DWORD type = 0;
    bool ok = (RegQueryValueExW(hKey, kRunValName, nullptr, &type, reinterpret_cast<BYTE*>(val), &sz) == ERROR_SUCCESS &&
               (type == REG_SZ || type == REG_EXPAND_SZ));
    RegCloseKey(hKey);
    if (!ok) return false;
    std::wstring w(val);
    for (auto& ch : w) ch = static_cast<wchar_t>(towlower(ch));
    return w.find(L"lumamode.exe") != std::wstring::npos;
}

void SetStartupEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) return;
    if (enable) {
        std::wstring cmd = L"\"" + GetExePath() + L"\" --tray";
        RegSetValueExW(hKey, kRunValName, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(cmd.c_str()),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(hKey, kRunValName);
    }
    RegCloseKey(hKey);
}

void EnsureTrayIconInOverflow() {
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings", 0, KEY_READ, &root) != ERROR_SUCCESS) return;
    wchar_t subName[128] = {};
    for (DWORD idx = 0; ; ++idx) {
        DWORD nameLen = 128;
        if (RegEnumKeyExW(root, idx, subName, &nameLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        HKEY sub = nullptr;
        if (RegOpenKeyExW(root, subName, 0, KEY_READ | KEY_SET_VALUE, &sub) == ERROR_SUCCESS) {
            wchar_t exeBuf[MAX_PATH * 2] = {};
            DWORD sz = sizeof(exeBuf);
            DWORD type = 0;
            if (RegQueryValueExW(sub, L"ExecutablePath", nullptr, &type, reinterpret_cast<BYTE*>(exeBuf), &sz) == ERROR_SUCCESS &&
                type == REG_SZ) {
                std::wstring p(exeBuf);
                for (auto& c : p) c = static_cast<wchar_t>(towlower(c));
                if (p.find(L"lumamode.exe") != std::wstring::npos) {
                    DWORD promoted = 0; // 0 = Keep inside Win11 ^ tray overflow arrow
                    RegSetValueExW(sub, L"IsPromoted", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&promoted), sizeof(promoted));
                }
            }
            RegCloseKey(sub);
        }
    }
    RegCloseKey(root);
}

bool IsInstanceRunning() {
    HANDLE m = CreateMutexW(nullptr, FALSE, kMutexName);
    if (!m) return false;
    bool exists = (GetLastError() == ERROR_ALREADY_EXISTS);
    CloseHandle(m);
    return exists;
}

std::string EscapeJsonStr(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\"') out += "\\\"";
        else out += c;
    }
    return out;
}

struct AppController {
    HINSTANCE hInst = nullptr;
    HICON appIcon = nullptr;
    HWND sinkHwnd = nullptr;
    HWND flyoutHwnd = nullptr;
    HWND osdHwnd = nullptr;
    std::vector<HWND> veilHwnds;
    UINT msgTaskbarCreated = 0;

    DisplayEngine* engine = nullptr;
    AppState state;
    std::vector<DisplaySnapshot> displays;
    bool nvApiAvail = false;
    bool blackoutActive = false;
    bool dpmsPending = false;
    int opacityPercent = 100;
    int trayRetries = 0;
    bool trayAdded = false;
    bool exiting = false;

    void RefreshKeepAwake() {
        if (!state.keepAwake) return;
        EXECUTION_STATE flags = ES_CONTINUOUS | ES_SYSTEM_REQUIRED;
        if (!dpmsPending) flags |= ES_DISPLAY_REQUIRED;
        SetThreadExecutionState(flags);
    }

    void AddOrRestoreTrayIcon() {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = sinkHwnd;
        nid.uID = 1;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = appIcon;

        std::wstring status = blackoutActive ? L"Blackout ON" : state.activePresetName;
        wchar_t tip[128] = {};
        _snwprintf_s(tip, _TRUNCATE, L"LumaMode - %s (%d%%)", status.c_str(), state.primaryBrightness);
        wcsncpy_s(nid.szTip, tip, _TRUNCATE);

        if (Shell_NotifyIconW(trayAdded ? NIM_MODIFY : NIM_ADD, &nid)) {
            trayAdded = true;
            KillTimer(sinkHwnd, kTimerTrayRetry);
            EnsureTrayIconInOverflow();
        } else if (!trayAdded) {
            if (Shell_NotifyIconW(NIM_ADD, &nid)) {
                trayAdded = true;
                KillTimer(sinkHwnd, kTimerTrayRetry);
                EnsureTrayIconInOverflow();
            } else if (trayRetries < 15) {
                trayRetries++;
                SetTimer(sinkHwnd, kTimerTrayRetry, 1000, nullptr);
            }
        }
    }

    void RemoveTrayIcon() {
        if (!trayAdded && !sinkHwnd) return;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = sinkHwnd;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        trayAdded = false;
    }

    void UpdateTrayAndFlyout() {
        if (trayAdded) AddOrRestoreTrayIcon();
        if (flyoutHwnd && IsWindow(flyoutHwnd)) {
            UpdateFlyoutWindow(flyoutHwnd, state, displays, nvApiAvail, blackoutActive, IsStartupEnabled());
        }
    }

    FlyoutCallbacks BuildFlyoutCallbacks() {
        FlyoutCallbacks cb{};
        cb.ctx = this;
        cb.onToggleHdr = [](void* p) { static_cast<AppController*>(p)->ToggleMasterHdr(false); };
        cb.onSelectMode = [](void* p, const ViewingModePreset* preset) { static_cast<AppController*>(p)->ApplyPreset(preset, true, false); };
        cb.onSlidersChanged = [](void* p, int pri, int sec, int depth, int blue, int vib) {
            auto* self = static_cast<AppController*>(p);
            self->state.primaryBrightness = pri;
            self->state.secondaryBrightness = sec;
            self->state.blackDepth = depth;
            self->state.antiBlue = blue;
            self->state.vibrance = vib;
            self->state.useCustomBrightness = true;
            self->state.activePresetName = self->state.hdrEnabled ? L"Custom HDR" : L"Custom SDR";
            self->engine->QueueLutPreviewAsync(self->state.hdrEnabled, pri, sec, depth, blue);
            if (self->trayAdded) self->AddOrRestoreTrayIcon();
            SetTimer(self->sinkHwnd, kTimerDebounce, 140, nullptr);
        };
        cb.onResetMode = [](void* p) {
            auto* self = static_cast<AppController*>(p);
            const ViewingModePreset* def = FindPreset(self->state.hdrEnabled ? L"HDR_CINEMA" : L"OLED_NATURAL");
            if (def) self->ApplyPreset(def, false, false);
        };
        cb.onToggleBlackout = [](void* p) { static_cast<AppController*>(p)->ToggleBlackout(); };
        cb.onMonitorsOff = [](void* p) { static_cast<AppController*>(p)->TriggerDpmsMonitorOff(); };
        cb.onToggleKeepAwake = [](void* p, bool on) {
            auto* self = static_cast<AppController*>(p);
            self->state.keepAwake = on;
            if (on) {
                self->RefreshKeepAwake();
                SetTimer(self->sinkHwnd, kTimerKeepAwake, 30000, nullptr);
            } else {
                KillTimer(self->sinkHwnd, kTimerKeepAwake);
                SetThreadExecutionState(ES_CONTINUOUS);
            }
            self->engine->SaveAppState(self->state);
        };
        cb.onToggleCaptureBypass = [](void* p, bool on) {
            auto* self = static_cast<AppController*>(p);
            self->state.excludeFromCapture = on;
            for (HWND vh : self->veilHwnds) {
                if (IsWindow(vh)) SetWindowDisplayAffinity(vh, on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
            }
            self->engine->SaveAppState(self->state);
        };
        cb.onToggleStartup = [](void*, bool on) { SetStartupEnabled(on); };
        cb.onClosed = [](void* p) { static_cast<AppController*>(p)->flyoutHwnd = nullptr; };
        return cb;
    }

    void ShowFlyout() {
        displays = engine->ProbeDisplays();
        if (flyoutHwnd && IsWindow(flyoutHwnd)) {
            UpdateFlyoutWindow(flyoutHwnd, state, displays, nvApiAvail, blackoutActive, IsStartupEnabled());
            ShowWindow(flyoutHwnd, SW_SHOWNORMAL);
            SetForegroundWindow(flyoutHwnd);
            return;
        }
        flyoutHwnd = CreateFlyoutWindow(hInst, state, displays, nvApiAvail, blackoutActive, IsStartupEnabled(), BuildFlyoutCallbacks(), true);
    }

    void ToggleFlyout() {
        if (flyoutHwnd && IsWindow(flyoutHwnd)) {
            DestroyWindow(flyoutHwnd);
            flyoutHwnd = nullptr;
            TrimProcessMemory();
        } else {
            ShowFlyout();
        }
    }

    void ShowBrightnessToast() {
        const wchar_t* hdrTag = state.hdrEnabled ? L"HDR ON" : L"HDR OFF";
        std::wstring priName = displays.empty() ? L"Primary" : displays[0].friendlyName;
        wchar_t msg[256] = {};
        if (displays.size() > 1) {
            _snwprintf_s(msg, _TRUNCATE, L"%s: %d%% | %s: %d%% | %s (%s)",
                priName.c_str(), state.primaryBrightness,
                displays[1].friendlyName.c_str(), state.secondaryBrightness,
                state.activePresetName.c_str(), hdrTag);
        } else {
            _snwprintf_s(msg, _TRUNCATE, L"%s: %d%% | %s (%s)",
                priName.c_str(), state.primaryBrightness,
                state.activePresetName.c_str(), hdrTag);
        }
        osdHwnd = CreateOrUpdateOsdPill(hInst, osdHwnd, msg, state.primaryBrightness, state.hdrEnabled);
    }

    void ToggleMasterHdr(bool showToast) {
        bool nextHdr = !state.hdrEnabled;
        state.hdrEnabled = nextHdr;
        state.useCustomBrightness = true;
        const ViewingModePreset* cur = FindPreset(state.activePresetName);
        if (!cur || cur->hdr != nextHdr) {
            state.activePresetName = nextHdr ? L"Custom HDR" : L"Custom SDR";
        }
        UpdateTrayAndFlyout();
        engine->SaveAppState(state);

        if (showToast) {
            osdHwnd = CreateOrUpdateOsdPill(hInst, osdHwnd,
                nextHdr ? L"HDR10 MODE: ON (Auto-Game HDR Active)" : L"HDR10 MODE: OFF (Pure SDR)",
                state.primaryBrightness, nextHdr);
        }

        struct HdrJob { DisplayEngine* eng; AppState st; };
        auto* job = new HdrJob{ engine, state };
        HANDLE th = CreateThread(nullptr, 65536, [](LPVOID lp) -> DWORD {
            auto* j = static_cast<HdrJob*>(lp);
            j->eng->SetHdrAndLevelsSync(
                j->st.hdrEnabled, j->st.primaryBrightness, j->st.secondaryBrightness,
                j->st.contrast, j->st.vibrance, j->st.blackDepth, j->st.antiBlue,
                j->st.useDdc, j->st.syncAutoHdr);
            delete j;
            TrimProcessMemory();
            return 0;
        }, job, 0, nullptr);
        if (th) CloseHandle(th);
    }

    void ApplyPreset(const ViewingModePreset* preset, bool saveCustom, bool showToast) {
        if (!preset) return;
        bool hdrChanged = (state.hdrEnabled != preset->hdr);
        state.hdrEnabled = preset->hdr;
        state.primaryBrightness = preset->priBri;
        state.secondaryBrightness = preset->secBri;
        state.blackDepth = preset->blackDepth;
        state.antiBlue = preset->antiBlue;
        state.contrast = preset->contrast;
        state.vibrance = preset->vibrance;
        state.activePresetName = preset->name;
        state.useCustomBrightness = saveCustom;

        UpdateTrayAndFlyout();
        engine->SaveAppState(state);

        if (showToast) {
            wchar_t msg[256] = {};
            _snwprintf_s(msg, _TRUNCATE, L"Mode: %s | %s | %d%%",
                preset->name, preset->hdr ? L"HDR ON" : L"HDR OFF", preset->priBri);
            osdHwnd = CreateOrUpdateOsdPill(hInst, osdHwnd, msg, preset->priBri, preset->hdr);
        }

        if (hdrChanged) {
            struct HdrJob { DisplayEngine* eng; AppState st; };
            auto* job = new HdrJob{ engine, state };
            HANDLE th = CreateThread(nullptr, 65536, [](LPVOID lp) -> DWORD {
                auto* j = static_cast<HdrJob*>(lp);
                j->eng->SetHdrAndLevelsSync(
                    j->st.hdrEnabled, j->st.primaryBrightness, j->st.secondaryBrightness,
                    j->st.contrast, j->st.vibrance, j->st.blackDepth, j->st.antiBlue,
                    j->st.useDdc, j->st.syncAutoHdr);
                delete j;
                TrimProcessMemory();
                return 0;
            }, job, 0, nullptr);
            if (th) CloseHandle(th);
        } else {
            engine->QueueLutPreviewAsync(preset->hdr, preset->priBri, preset->secBri, preset->blackDepth, preset->antiBlue);
            engine->QueueHardwareSyncAsync(preset->hdr, preset->priBri, preset->secBri, preset->contrast, preset->vibrance, preset->blackDepth, preset->antiBlue, state.useDdc);
        }
    }

    void DestroyVeils() {
        for (HWND vh : veilHwnds) {
            if (IsWindow(vh)) DestroyWindow(vh);
        }
        veilHwnds.clear();
    }

    void RebuildVeils(bool allowHint) {
        DestroyVeils();
        displays = engine->ProbeDisplays();
        int pct = std::max(20, std::min(100, opacityPercent));
        BYTE alpha = static_cast<BYTE>(std::max(51L, std::min(255L, std::lround(pct * 255.0 / 100.0))));
        for (const auto& d : displays) {
            HWND vh = CreateVeilWindow(hInst, d.bounds, alpha, state.excludeFromCapture, allowHint && d.isPrimary);
            if (vh) veilHwnds.push_back(vh);
        }
    }

    void SetBlackout(bool active, bool allowHint) {
        if (active == blackoutActive) {
            if (active) RebuildVeils(false);
            return;
        }
        blackoutActive = active;
        if (active) {
            dpmsPending = false;
            if (flyoutHwnd && IsWindow(flyoutHwnd)) {
                DestroyWindow(flyoutHwnd);
                flyoutHwnd = nullptr;
            }
            RebuildVeils(allowHint);
            SetTimer(sinkHwnd, kTimerTopMost, 2000, nullptr);
            if (state.useDdc) {
                HANDLE th = CreateThread(nullptr, 65536, [](LPVOID lp) -> DWORD {
                    static_cast<DisplayEngine*>(lp)->DimAllMonitorsForBlackout(false);
                    TrimProcessMemory();
                    return 0;
                }, engine, 0, nullptr);
                if (th) CloseHandle(th);
            }
        } else {
            dpmsPending = false;
            KillTimer(sinkHwnd, kTimerDpmsDelay);
            KillTimer(sinkHwnd, kTimerTopMost);
            DestroyVeils();
            if (engine->HasPendingBlackoutRecovery()) {
                HANDLE th = CreateThread(nullptr, 65536, [](LPVOID lp) -> DWORD {
                    static_cast<DisplayEngine*>(lp)->RestoreBlackoutMonitors(false);
                    TrimProcessMemory();
                    return 0;
                }, engine, 0, nullptr);
                if (th) CloseHandle(th);
            }
            TrimProcessMemory();
        }
        RefreshKeepAwake();
        UpdateTrayAndFlyout();
    }

    void ToggleBlackout() { SetBlackout(!blackoutActive, false); }

    void TriggerDpmsMonitorOff() {
        if (!blackoutActive) SetBlackout(true, false);
        dpmsPending = true;
        RefreshKeepAwake();
        SetTimer(sinkHwnd, kTimerDpmsDelay, 500, nullptr);
    }

    void SendMonitorPowerOff() {
        dpmsPending = true;
        RefreshKeepAwake();
        if (state.useDdc) {
            HANDLE th = CreateThread(nullptr, 65536, [](LPVOID lp) -> DWORD {
                static_cast<DisplayEngine*>(lp)->SetMonitorsDpmPowerMode(kPowerDpmOff);
                TrimProcessMemory();
                return 0;
            }, engine, 0, nullptr);
            if (th) CloseHandle(th);
        }
        SendNotifyMessageW(HWND_BROADCAST, WM_SYSCOMMAND, SC_MONITORPOWER, kMonitorOff);
    }

    void ShowTrayContextMenu() {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;

        AppendMenuW(menu, MF_STRING, kMenuOpenFlyout, L"Open LumaMode Control Center (Ctrl+Alt+L)");
        AppendMenuW(menu, MF_STRING | (state.hdrEnabled ? MF_CHECKED : 0), kMenuToggleHdr, L"Master HDR10 On / Off (Ctrl+Alt+H)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        int count = 0;
        const ViewingModePreset* presets = GetAllPresets(count);
        for (int i = 0; i < count; ++i) {
            bool chk = (_wcsicmp(presets[i].name, state.activePresetName.c_str()) == 0);
            AppendMenuW(menu, MF_STRING | (chk ? MF_CHECKED : 0), kMenuModeBase + i, presets[i].menuText);
        }

        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (blackoutActive ? MF_CHECKED : 0), kMenuBlackout, L"Stealth Blackout Active (Ctrl+Alt+B)");
        AppendMenuW(menu, MF_STRING, kMenuMonitorsOff, L"Physical Monitors Off - DPMS (Ctrl+Alt+O)");
        AppendMenuW(menu, MF_STRING | (state.useDdc ? MF_CHECKED : 0), kMenuUseDdc, L"Hardware Backlight Control (DDC/CI)");
        AppendMenuW(menu, MF_STRING | (state.excludeFromCapture ? MF_CHECKED : 0), kMenuCaptureBypass, L"Capture-Invisible Blackout Veil");
        AppendMenuW(menu, MF_STRING | (state.keepAwake ? MF_CHECKED : 0), kMenuKeepAwake, L"Keep PC Awake");
        AppendMenuW(menu, MF_STRING | (IsStartupEnabled() ? MF_CHECKED : 0), kMenuStartup, L"Start with Windows");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kMenuRestoreNow, L"Restore Monitors Now");
        AppendMenuW(menu, MF_STRING, kMenuExit, L"Exit & Restore (Ctrl+Alt+Q)");

        POINT pt{};
        GetCursorPos(&pt);
        SetForegroundWindow(sinkHwnd);
        UINT cmd = static_cast<UINT>(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN | TPM_BOTTOMALIGN, pt.x, pt.y, 0, sinkHwnd, nullptr));
        PostMessageW(sinkHwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);

        if (cmd == kMenuOpenFlyout) ShowFlyout();
        else if (cmd == kMenuToggleHdr) ToggleMasterHdr(false);
        else if (cmd >= kMenuModeBase && cmd < kMenuModeBase + static_cast<UINT>(count)) {
            ApplyPreset(&presets[cmd - kMenuModeBase], true, false);
        }
        else if (cmd == kMenuBlackout) ToggleBlackout();
        else if (cmd == kMenuMonitorsOff) TriggerDpmsMonitorOff();
        else if (cmd == kMenuUseDdc) {
            state.useDdc = !state.useDdc;
            engine->SaveAppState(state);
            UpdateTrayAndFlyout();
        }
        else if (cmd == kMenuCaptureBypass) {
            state.excludeFromCapture = !state.excludeFromCapture;
            for (HWND vh : veilHwnds) {
                if (IsWindow(vh)) SetWindowDisplayAffinity(vh, state.excludeFromCapture ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
            }
            engine->SaveAppState(state);
            UpdateTrayAndFlyout();
        }
        else if (cmd == kMenuKeepAwake) {
            state.keepAwake = !state.keepAwake;
            if (state.keepAwake) { RefreshKeepAwake(); SetTimer(sinkHwnd, kTimerKeepAwake, 30000, nullptr); }
            else { KillTimer(sinkHwnd, kTimerKeepAwake); SetThreadExecutionState(ES_CONTINUOUS); }
            engine->SaveAppState(state);
            UpdateTrayAndFlyout();
        }
        else if (cmd == kMenuStartup) {
            SetStartupEnabled(!IsStartupEnabled());
            UpdateTrayAndFlyout();
        }
        else if (cmd == kMenuRestoreNow) {
            if (blackoutActive) SetBlackout(false, false);
            else engine->RestoreBlackoutMonitors(false);
        }
        else if (cmd == kMenuExit) {
            ExitAndRestore();
        }
        TrimProcessMemory();
    }

    void RegisterHotkeys() {
        UINT mod = MOD_CONTROL | MOD_ALT;
        RegisterHotKey(sinkHwnd, kHkUp, mod, VK_UP);
        RegisterHotKey(sinkHwnd, kHkDown, mod, VK_DOWN);
        RegisterHotKey(sinkHwnd, kHkCycleMode, mod | MOD_NOREPEAT, 'M');
        RegisterHotKey(sinkHwnd, kHkToggleHdr, mod | MOD_NOREPEAT, 'H');
        RegisterHotKey(sinkHwnd, kHkToggleBlackout, mod | MOD_NOREPEAT, 'B');
        RegisterHotKey(sinkHwnd, kHkDpmsOff, mod | MOD_NOREPEAT, 'O');
        RegisterHotKey(sinkHwnd, kHkFlyout, mod | MOD_NOREPEAT, 'L');
        RegisterHotKey(sinkHwnd, kHkExit, mod | MOD_NOREPEAT, 'Q');
    }

    void UnregisterHotkeys() {
        for (int id = kHkUp; id <= kHkExit; ++id) UnregisterHotKey(sinkHwnd, id);
    }

    void ExitAndRestore() {
        if (exiting) return;
        exiting = true;

        KillTimer(sinkHwnd, kTimerDebounce);
        KillTimer(sinkHwnd, kTimerTopMost);
        KillTimer(sinkHwnd, kTimerKeepAwake);
        KillTimer(sinkHwnd, kTimerDpmsDelay);
        KillTimer(sinkHwnd, kTimerTrayRetry);

        DestroyVeils();
        if (flyoutHwnd && IsWindow(flyoutHwnd)) { DestroyWindow(flyoutHwnd); flyoutHwnd = nullptr; }
        if (osdHwnd && IsWindow(osdHwnd)) { DestroyWindow(osdHwnd); osdHwnd = nullptr; }

        if (engine->HasPendingBlackoutRecovery()) {
            engine->RestoreBlackoutMonitors(false);
        }
        SetThreadExecutionState(ES_CONTINUOUS);
        UnregisterHotkeys();
        RemoveTrayIcon();
        PostQuitMessage(0);
    }
};

LRESULT CALLBACK SinkWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<AppController*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (app && app->msgTaskbarCreated != 0 && msg == app->msgTaskbarCreated) {
        app->trayAdded = false;
        app->AddOrRestoreTrayIcon();
        TrimProcessMemory();
        return 0;
    }

    switch (msg) {
    case WM_TRAYICON:
        if (app) {
            if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
                app->ToggleFlyout();
            } else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                app->ShowTrayContextMenu();
            }
        }
        return 0;

    case WM_APP_IPC:
        if (app) {
            if (wp == kIpcFlyout) app->ShowFlyout();
            else if (wp == kIpcToggleBlackout) app->ToggleBlackout();
            else if (wp == kIpcBlackoutOn) app->SetBlackout(true, false);
            else if (wp == kIpcDpmsOff) app->TriggerDpmsMonitorOff();
            else if (wp == kIpcExitRestore) app->ExitAndRestore();
        }
        return 0;

    case WM_HOTKEY:
        if (app) {
            int id = static_cast<int>(wp);
            if (id == kHkUp || id == kHkDown) {
                int delta = (id == kHkUp) ? 5 : -5;
                app->state.primaryBrightness = std::max(0, std::min(100, app->state.primaryBrightness + delta));
                app->state.secondaryBrightness = std::max(0, std::min(100, app->state.secondaryBrightness + delta));
                app->state.useCustomBrightness = true;
                app->state.activePresetName = app->state.hdrEnabled ? L"Custom HDR" : L"Custom SDR";
                app->UpdateTrayAndFlyout();
                app->engine->QueueLutPreviewAsync(app->state.hdrEnabled, app->state.primaryBrightness, app->state.secondaryBrightness, app->state.blackDepth, app->state.antiBlue);
                app->ShowBrightnessToast();
                SetTimer(hwnd, kTimerDebounce, 140, nullptr);
            } else if (id == kHkCycleMode) {
                int cnt = 0;
                const ViewingModePreset* presets = GetAllPresets(cnt);
                int curIdx = -1;
                for (int i = 0; i < cnt; ++i) {
                    if (_wcsicmp(presets[i].name, app->state.activePresetName.c_str()) == 0) { curIdx = i; break; }
                }
                app->ApplyPreset(&presets[(curIdx + 1) % cnt], true, true);
            } else if (id == kHkToggleHdr) {
                app->ToggleMasterHdr(true);
            } else if (id == kHkToggleBlackout) {
                app->ToggleBlackout();
            } else if (id == kHkDpmsOff) {
                app->TriggerDpmsMonitorOff();
            } else if (id == kHkFlyout) {
                app->ToggleFlyout();
            } else if (id == kHkExit) {
                app->ExitAndRestore();
            }
        }
        return 0;

    case WM_TIMER:
        if (app) {
            if (wp == kTimerDebounce) {
                KillTimer(hwnd, kTimerDebounce);
                app->engine->SaveAppState(app->state);
                app->engine->QueueHardwareSyncAsync(
                    app->state.hdrEnabled, app->state.primaryBrightness, app->state.secondaryBrightness,
                    app->state.contrast, app->state.vibrance, app->state.blackDepth, app->state.antiBlue, app->state.useDdc);
            } else if (wp == kTimerTopMost && app->blackoutActive) {
                for (HWND vh : app->veilHwnds) {
                    if (IsWindow(vh)) SetWindowPos(vh, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
            } else if (wp == kTimerKeepAwake) {
                app->RefreshKeepAwake();
            } else if (wp == kTimerDpmsDelay) {
                KillTimer(hwnd, kTimerDpmsDelay);
                app->SendMonitorPowerOff();
            } else if (wp == kTimerTrayRetry) {
                app->AddOrRestoreTrayIcon();
            }
        }
        return 0;

    case WM_DISPLAYCHANGE:
        if (app && app->blackoutActive) {
            app->RebuildVeils(false);
        }
        return 0;

    case WM_ENDSESSION:
        if (wp && app) {
            if (app->engine->HasPendingBlackoutRecovery()) {
                app->engine->RestoreBlackoutMonitors(false);
            }
            SetThreadExecutionState(ES_CONTINUOUS);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int RunStatus(DisplayEngine& engine) {
    bool running = IsInstanceRunning();
    bool pending = engine.HasPendingBlackoutRecovery();
    auto displays = engine.ProbeDisplays();
    AppState st = engine.LoadAppState(engine.GetPrimaryHdrState());
    bool nvApi = engine.IsNvApiAvailable();

    std::string json = "{\n";
    json += "  \"Version\": \"" + EscapeJsonStr(WideToUtf8(kVersionString)) + "\",\n";
    json += std::string("  \"RunningInstance\": ") + (running ? "true" : "false") + ",\n";
    json += std::string("  \"PendingBlackoutRecovery\": ") + (pending ? "true" : "false") + ",\n";
    json += std::string("  \"NvApiAvailable\": ") + (nvApi ? "true" : "false") + ",\n";
    json += "  \"AppStatePath\": \"" + EscapeJsonStr(WideToUtf8(engine.AppStatePath())) + "\",\n";
    json += "  \"BlackoutStatePath\": \"" + EscapeJsonStr(WideToUtf8(engine.BlackoutStatePath())) + "\",\n";
    json += "  \"ActivePreset\": \"" + EscapeJsonStr(WideToUtf8(st.activePresetName)) + "\",\n";
    json += std::string("  \"HdrEnabled\": ") + (st.hdrEnabled ? "true" : "false") + ",\n";
    char numBuf[128] = {};
    _snprintf_s(numBuf, _TRUNCATE, "  \"PrimaryBrightness\": %d,\n  \"SecondaryBrightness\": %d,\n",
        st.primaryBrightness, st.secondaryBrightness);
    json += numBuf;
    json += "  \"Displays\": [\n";
    for (size_t i = 0; i < displays.size(); ++i) {
        const auto& d = displays[i];
        char item[768] = {};
        _snprintf_s(item, _TRUNCATE,
            "    {\n"
            "      \"DeviceName\": \"%s\",\n"
            "      \"FriendlyName\": \"%s\",\n"
            "      \"Primary\": %s,\n"
            "      \"RefreshHz\": %.1f,\n"
            "      \"HdrSupported\": %s,\n"
            "      \"HdrActive\": %s,\n"
            "      \"SdrWhiteLevel\": %lu,\n"
            "      \"DdcSupported\": %s,\n"
            "      \"DdcKey\": \"%s\",\n"
            "      \"Brightness\": %lu,\n"
            "      \"Bounds\": { \"Left\": %ld, \"Top\": %ld, \"Width\": %ld, \"Height\": %ld }\n"
            "    }%s\n",
            EscapeJsonStr(WideToUtf8(d.deviceName)).c_str(),
            EscapeJsonStr(WideToUtf8(d.friendlyName)).c_str(),
            d.isPrimary ? "true" : "false",
            d.refreshHz,
            d.hdrSupported ? "true" : "false",
            d.hdrActive ? "true" : "false",
            static_cast<unsigned long>(d.sdrWhiteLevel),
            d.ddcSupported ? "true" : "false",
            EscapeJsonStr(WideToUtf8(d.ddcKey)).c_str(),
            static_cast<unsigned long>(d.currentBrightness),
            d.bounds.left, d.bounds.top, d.bounds.right - d.bounds.left, d.bounds.bottom - d.bounds.top,
            (i + 1 < displays.size()) ? "," : "");
        json += item;
    }
    json += "  ]\n}\n";
    WriteStdoutUtf8(json);
    return 0;
}

int RunMonitorsOff(DisplayEngine& engine) {
    int dimmed = engine.DimAllMonitorsForBlackout(false);
    int dpmOff = engine.SetMonitorsDpmPowerMode(kPowerDpmOff);

    HWND tmp = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (tmp) {
        SendMessageW(tmp, WM_SYSCOMMAND, SC_MONITORPOWER, kMonitorOff);
        DestroyWindow(tmp);
    }
    SendNotifyMessageW(HWND_BROADCAST, WM_SYSCOMMAND, SC_MONITORPOWER, kMonitorOff);

    SavedBrightnessState saved;
    int savedCount = engine.LoadBlackoutStateFile(saved) ? static_cast<int>(saved.monitors.size()) : 0;

    char buf[512] = {};
    _snprintf_s(buf, _TRUNCATE,
        "{\n"
        "  \"dimmed_monitors\": %d,\n"
        "  \"ddc_dpm_off_monitors\": %d,\n"
        "  \"sc_monitorpower_sent\": true,\n"
        "  \"state_file\": \"%s\",\n"
        "  \"saved_originals\": %d\n"
        "}\n",
        dimmed, dpmOff, EscapeJsonStr(WideToUtf8(engine.BlackoutStatePath())).c_str(), savedCount);
    WriteStdoutUtf8(buf);
    return 0;
}

int RunRestore(DisplayEngine& engine) {
    bool signaled = false;
    HWND sink = FindWindowW(kSinkClassName, L"LumaModeSink");
    if (sink) {
        DWORD_PTR res = 0;
        if (SendMessageTimeoutW(sink, WM_APP_IPC, kIpcExitRestore, 0, SMTO_ABORTIFHUNG, 1500, &res) != 0) {
            signaled = true;
        } else {
            PostMessageW(sink, WM_APP_IPC, kIpcExitRestore, 0);
            signaled = true;
        }
        for (int i = 0; i < 20; ++i) {
            if (!IsInstanceRunning()) break;
            Sleep(75);
        }
    }

    int directRestored = 0;
    if (engine.HasPendingBlackoutRecovery()) {
        directRestored = engine.RestoreBlackoutMonitors(false);
    } else {
        engine.WakeAllMonitors();
    }

    SetThreadExecutionState(ES_CONTINUOUS);
    char buf[160] = {};
    _snprintf_s(buf, _TRUNCATE, "LumaMode restore complete (signaled_running=%s, direct_restored=%d).\n",
        signaled ? "true" : "false", directRestored);
    WriteStdoutUtf8(buf);
    return 0;
}

int RunApply(DisplayEngine& engine, const CliOptions& opt) {
    AppState st = engine.LoadAppState(engine.GetPrimaryHdrState());
    if (!opt.presetArg.empty()) {
        const ViewingModePreset* p = FindPreset(opt.presetArg);
        if (!p) {
            WriteStdoutUtf8("Unknown preset: " + WideToUtf8(opt.presetArg) + "\n");
            return 1;
        }
        st.hdrEnabled = p->hdr;
        st.primaryBrightness = p->priBri;
        st.secondaryBrightness = p->secBri;
        st.blackDepth = p->blackDepth;
        st.antiBlue = p->antiBlue;
        st.contrast = p->contrast;
        st.vibrance = p->vibrance;
        st.activePresetName = p->name;
    }
    if (!opt.hdrArg.empty()) {
        st.hdrEnabled = (EqualsInsensitive(opt.hdrArg.c_str(), L"on") || EqualsInsensitive(opt.hdrArg.c_str(), L"1") || EqualsInsensitive(opt.hdrArg.c_str(), L"true"));
    }
    if (opt.brightnessArg >= 0) {
        st.primaryBrightness = opt.brightnessArg;
        st.secondaryBrightness = opt.brightnessArg;
    }
    st.useCustomBrightness = true;
    engine.SaveAppState(st);
    engine.SetHdrAndLevelsSync(
        st.hdrEnabled, st.primaryBrightness, st.secondaryBrightness,
        st.contrast, st.vibrance, st.blackDepth, st.antiBlue,
        opt.useDdc && st.useDdc, st.syncAutoHdr);

    char buf[256] = {};
    _snprintf_s(buf, _TRUNCATE, "Applied: %s | HDR=%s | Brightness=%d%%/%d%%\n",
        WideToUtf8(st.activePresetName).c_str(), st.hdrEnabled ? "ON" : "OFF",
        st.primaryBrightness, st.secondaryBrightness);
    WriteStdoutUtf8(buf);
    return 0;
}

void PrintHelp() {
    WriteStdoutUtf8(
        "LumaMode v2.1.0 — Pure Native Win32 HDR10, DDC/CI Brightness, Viewing Modes & Stealth Blackout\n\n"
        "Usage: LumaMode.exe [options]\n"
        "  --flyout                 Open Control Center flyout near system tray (default)\n"
        "  --tray                   Start quietly in Windows 11 ^ tray overflow (<1 MB RAM)\n"
        "  --mode <id>              Apply preset (HDR_CINEMA, HDR_VIVID, HDR_DARK, 4K_RAW,\n"
        "                           OLED_NATURAL, COMFORT_DAILY, EYECARE_WARM, MIDNIGHT_DARK)\n"
        "  --hdr <on|off>           Switch Master HDR10 state\n"
        "  --brightness <0-100>     Set display brightness percentage\n"
        "  --blackout | /s          Activate per-monitor stealth blackout + 0%% backlight + keep-awake\n"
        "  --dpms-off               Combined with --blackout, also send DPMS monitor standby\n"
        "  --monitors-off           One-shot DDC/CI dim + DPM Off (0xD6=4) + DPMS standby\n"
        "  --restore | --exit       Wake monitors, restore brightness, and cleanly exit\n"
        "  --status                 Print read-only JSON diagnostics for all displays\n"
        "  --self-test              Run 16-check non-destructive verification suite\n"
        "  --render-preview <path>  Render Flyout UI screenshot offscreen to PNG\n"
        "  /c | /p <hwnd>           Windows Screen Saver config / preview\n"
        "  --version | --help       Show version or help\n");
}

} // namespace

CliOptions ParseCliOptions(int argc, wchar_t** argv) {
    CliOptions opt;
    for (int i = 1; i < argc; ++i) {
        std::wstring raw = argv[i] ? argv[i] : L"";
        std::wstring low = raw;
        for (auto& c : low) c = static_cast<wchar_t>(towlower(c));
        if (low.empty()) continue;

        if (low == L"--flyout" || low == L"-flyout") {
            opt.mode = RunMode::Flyout;
        } else if (low == L"--tray" || low == L"-tray") {
            opt.mode = RunMode::Tray;
        } else if (low == L"--blackout" || low == L"/s" || low == L"-s") {
            opt.mode = RunMode::Blackout;
            opt.explicitBlackoutArg = true;
        } else if (low == L"--dpms-off" || low == L"-dpms-off") {
            opt.dpmsOff = true;
        } else if (low == L"--monitors-off" || low == L"-monitors-off") {
            opt.mode = RunMode::MonitorsOff;
        } else if (low == L"--restore" || low == L"--exit") {
            opt.mode = RunMode::Restore;
        } else if (low == L"--status") {
            opt.mode = RunMode::Status;
        } else if (low == L"--self-test") {
            opt.mode = RunMode::SelfTest;
        } else if (low == L"--version" || low == L"-v") {
            opt.mode = RunMode::Version;
        } else if (low == L"--help" || low == L"-h" || low == L"/?") {
            opt.mode = RunMode::Help;
        } else if (low == L"--no-ddc") {
            opt.useDdc = false;
        } else if (low == L"--no-capture-bypass") {
            opt.excludeFromCapture = false;
        } else if (low == L"--no-keep-awake") {
            opt.keepAwake = false;
        } else if (low == L"--silent") {
            opt.silent = true;
        } else if (low == L"--render-preview" && i + 1 < argc) {
            opt.mode = RunMode::RenderPreview;
            opt.renderPreviewPath = argv[++i];
        } else if (low == L"--mode" && i + 1 < argc) {
            opt.mode = RunMode::Apply;
            opt.presetArg = argv[++i];
        } else if (low == L"--hdr" && i + 1 < argc) {
            opt.mode = RunMode::Apply;
            opt.hdrArg = argv[++i];
        } else if (low == L"--brightness" && i + 1 < argc) {
            int bv = _wtoi(argv[++i]);
            opt.mode = RunMode::Apply;
            opt.brightnessArg = std::max(0, std::min(100, bv));
        } else if (low == L"--opacity" && i + 1 < argc) {
            opt.opacityPercent = std::max(20, std::min(100, _wtoi(argv[++i])));
        } else if (StartsWithInsensitive(low, L"--opacity=")) {
            opt.opacityPercent = std::max(20, std::min(100, _wtoi(low.c_str() + 10)));
        } else if (low == L"/c" || low == L"-c" || low == L"--config" || StartsWithInsensitive(low, L"/c:") || StartsWithInsensitive(low, L"-c:")) {
            opt.mode = RunMode::Config;
            size_t colon = low.find(L':');
            if (colon != std::wstring::npos) {
                opt.configOwnerHwnd = reinterpret_cast<HWND>(static_cast<LONG_PTR>(_wtoll(low.c_str() + colon + 1)));
            }
        } else if (low == L"/p" || low == L"-p" || StartsWithInsensitive(low, L"/p:") || StartsWithInsensitive(low, L"-p:")) {
            opt.mode = RunMode::Preview;
            size_t colon = low.find(L':');
            if (colon != std::wstring::npos) {
                opt.previewParentHwnd = reinterpret_cast<HWND>(static_cast<LONG_PTR>(_wtoll(low.c_str() + colon + 1)));
            } else if (i + 1 < argc) {
                opt.previewParentHwnd = reinterpret_cast<HWND>(static_cast<LONG_PTR>(_wtoll(argv[++i])));
            }
        }
    }
    return opt;
}

int RunSelfTest() {
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    HICON icon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
    RegisterUiWindowClasses(hInst, icon);

    wchar_t tempBase[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempBase);
    wchar_t tempDir[MAX_PATH] = {};
    _snwprintf_s(tempDir, _TRUNCATE, L"%sLumaMode_ST_%lu_%lu", tempBase, GetCurrentProcessId(), GetTickCount());
    CreateDirectoryW(tempDir, nullptr);

    DisplayEngine engine(tempDir);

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
    bool lowMemoryOk = false;

    auto displays = engine.ProbeDisplays();
    int detectedCount = static_cast<int>(displays.size());
    int ddcCount = 0;
    displaysDetectedOk = (detectedCount >= 1);
    for (const auto& d : displays) {
        if (d.friendlyName.empty()) friendlyNamesOk = false;
        if (d.ddcSupported) ddcCount++;
    }

    int modeCount = 0;
    const ViewingModePreset* presets = GetAllPresets(modeCount);
    int hdrCount = 0, sdrCount = 0;
    for (int m = 0; m < modeCount; ++m) {
        if (presets[m].hdr) hdrCount++; else sdrCount++;
        uint16_t ramp[768] = {};
        DisplayEngine::BuildOledAntiBlueRamp(presets[m].priBri, presets[m].blackDepth, presets[m].antiBlue, ramp);
        for (int ch = 0; ch < 3; ++ch) {
            int off = ch * 256;
            for (int i = 1; i < 256; ++i) {
                if (ramp[off + i] < ramp[off + i - 1]) oledLutMathOk = false;
            }
        }
        if (presets[m].antiBlue > 0 && ramp[767] > ramp[255]) oledLutMathOk = false;
    }
    eightModesOk = (modeCount == 8 && hdrCount == 3 && sdrCount == 5);

    // Crash recovery guard (dryRun=true)
    engine.DimAllMonitorsForBlackout(true);
    SavedBrightnessState s1, s2;
    if (engine.LoadBlackoutStateFile(s1) && s1.active) {
        engine.DimAllMonitorsForBlackout(true);
        if (engine.LoadBlackoutStateFile(s2) && s2.active && s2.monitors.size() == s1.monitors.size() &&
            (s1.monitors.empty() || s2.monitors[0].originalBrightness == s1.monitors[0].originalBrightness)) {
            engine.RestoreBlackoutMonitors(true);
            crashRecoveryGuardOk = (GetFileAttributesW(engine.BlackoutStatePath().c_str()) == INVALID_FILE_ATTRIBUTES);
        }
    }

    // Target window + Veil + OSD checks
    RECT priBounds = displays.empty() ? RECT{ 0, 0, 1280, 720 } : displays[0].bounds;
    HWND targetHwnd = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"Target", WS_POPUP | WS_VISIBLE | SS_NOTIFY,
        priBounds.left + 240, priBounds.top + 180, 400, 300, nullptr, nullptr, hInst, nullptr);
    SetForegroundWindow(targetHwnd);
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    HWND beforeFg = GetForegroundWindow();

    std::vector<HWND> veils;
    DWORD reqVeilEx = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    for (const auto& d : displays) {
        HWND vh = CreateVeilWindow(hInst, d.bounds, 255, true, false);
        if (vh) veils.push_back(vh);
    }
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    HWND afterFg = GetForegroundWindow();

    for (size_t i = 0; i < veils.size() && i < displays.size(); ++i) {
        RECT wr{};
        GetWindowRect(veils[i], &wr);
        if (!EqualRect(&wr, &displays[i].bounds)) veilBoundsExactOk = false;
        LONG_PTR ex = GetWindowLongPtrW(veils[i], GWL_EXSTYLE);
        if ((static_cast<DWORD>(ex) & reqVeilEx) != reqVeilEx) veilExStylesOk = false;
        DWORD aff = 0;
        if (!GetWindowDisplayAffinity(veils[i], &aff) || aff != WDA_EXCLUDEFROMCAPTURE) veilCaptureExcludeOk = false;
        SetWindowPos(veils[i], HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    HWND afterTopMostFg = GetForegroundWindow();

    bool fgIsVeil = false;
    for (HWND vh : veils) {
        if (afterFg == vh || afterTopMostFg == vh) fgIsVeil = true;
    }
    veilZeroFocusStealOk = (!fgIsVeil && afterFg == beforeFg && afterTopMostFg == beforeFg);

    POINT hitPt{ priBounds.left + 440, priBounds.top + 330 };
    HWND hitHwnd = WindowFromPoint(hitPt);
    bool hitIsVeil = false;
    for (HWND vh : veils) if (hitHwnd == vh) hitIsVeil = true;
    veilClickThroughOk = (!hitIsVeil && hitHwnd == targetHwnd);

    for (HWND vh : veils) DestroyWindow(vh);
    veils.clear();

    HWND osd = CreateOrUpdateOsdPill(hInst, nullptr, L"LumaMode SelfTest", 68, true);
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    HWND osdFg = GetForegroundWindow();
    DWORD reqOsdEx = WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    DWORD osdEx = osd ? static_cast<DWORD>(GetWindowLongPtrW(osd, GWL_EXSTYLE)) : 0;
    osdPillNoActivateOk = (osd && osdFg != osd && osdFg == beforeFg && ((osdEx & reqOsdEx) == reqOsdEx));
    if (osd) DestroyWindow(osd);
    if (targetHwnd) DestroyWindow(targetHwnd);

    EXECUTION_STATE prevEs = SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
    EXECUTION_STATE resetEs = SetThreadExecutionState(ES_CONTINUOUS);
    keepAwakeApiOk = (prevEs != 0 && resetEs != 0);

    HWND hkSink = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    if (hkSink) {
        UINT mod = MOD_CONTROL | MOD_ALT;
        bool r1 = RegisterHotKey(hkSink, 901, mod, VK_UP) != FALSE;
        bool r2 = RegisterHotKey(hkSink, 902, mod, VK_DOWN) != FALSE;
        bool r3 = RegisterHotKey(hkSink, 903, mod | MOD_NOREPEAT, 'M') != FALSE;
        bool r4 = RegisterHotKey(hkSink, 904, mod | MOD_NOREPEAT, 'H') != FALSE;
        bool r5 = RegisterHotKey(hkSink, 905, mod | MOD_NOREPEAT, 'B') != FALSE;
        bool r6 = RegisterHotKey(hkSink, 906, mod | MOD_NOREPEAT, 'O') != FALSE;
        bool r7 = RegisterHotKey(hkSink, 907, mod | MOD_NOREPEAT, 'L') != FALSE;
        bool r8 = RegisterHotKey(hkSink, 908, mod | MOD_NOREPEAT, 'Q') != FALSE;
        for (int id = 901; id <= 908; ++id) UnregisterHotKey(hkSink, id);
        hotkeysRegisterOk = (r1 && r2 && r3 && r4 && r5 && r6 && r7 && r8);
        DestroyWindow(hkSink);
    }

    wchar_t* a1[] = { L"x", L"--tray" };
    wchar_t* a2[] = { L"x", L"/s" };
    wchar_t* a3[] = { L"x", L"/c:12345" };
    wchar_t* a4[] = { L"x", L"/p", L"67890" };
    wchar_t* a5[] = { L"x", L"--monitors-off" };
    wchar_t* a6[] = { L"x", L"--restore" };
    wchar_t* a7[] = { L"x", L"--mode", L"HDR_DARK", L"--brightness", L"40" };
    auto o1 = ParseCliOptions(2, a1);
    auto o2 = ParseCliOptions(2, a2);
    auto o3 = ParseCliOptions(2, a3);
    auto o4 = ParseCliOptions(3, a4);
    auto o5 = ParseCliOptions(2, a5);
    auto o6 = ParseCliOptions(2, a6);
    auto o7 = ParseCliOptions(5, a7);
    cliAndScrParseOk =
        o1.mode == RunMode::Tray &&
        o2.mode == RunMode::Blackout &&
        o3.mode == RunMode::Config && o3.configOwnerHwnd == reinterpret_cast<HWND>(static_cast<LONG_PTR>(12345)) &&
        o4.mode == RunMode::Preview && o4.previewParentHwnd == reinterpret_cast<HWND>(static_cast<LONG_PTR>(67890)) &&
        o5.mode == RunMode::MonitorsOff &&
        o6.mode == RunMode::Restore &&
        o7.mode == RunMode::Apply && o7.presetArg == L"HDR_DARK" && o7.brightnessArg == 40;

    AppState st = engine.LoadAppState(true);
    std::wstring pngTest = std::wstring(tempDir) + L"\\flyout_test.png";
    if (RenderFlyoutPreviewPng(hInst, st, displays, engine.IsNvApiAvailable(), pngTest)) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(pngTest.c_str(), GetFileExInfoStandard, &fad) && fad.nFileSizeLow > 1024) {
            flyoutInstantiationOk = true;
        }
        DeleteFileW(pngTest.c_str());
    }

    RemoveDirectoryW(tempDir);

    // Measure working set after TrimProcessMemory (pure idle native target)
    TrimProcessMemory();
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc));
    SIZE_T wsKb = pmc.WorkingSetSize / 1024;
    SIZE_T privKb = pmc.PrivateUsage / 1024;
    lowMemoryOk = (pmc.WorkingSetSize < 4u * 1024u * 1024u);

    bool allPassed =
        displaysDetectedOk && friendlyNamesOk && oledLutMathOk && eightModesOk &&
        veilBoundsExactOk && veilExStylesOk && veilCaptureExcludeOk && veilClickThroughOk &&
        veilZeroFocusStealOk && osdPillNoActivateOk && keepAwakeApiOk && crashRecoveryGuardOk &&
        hotkeysRegisterOk && cliAndScrParseOk && flyoutInstantiationOk && lowMemoryOk;

    auto bstr = [](bool v) { return v ? "true" : "false"; };
    char out[2048] = {};
    _snprintf_s(out, _TRUNCATE,
        "{\n"
        "  \"all_passed\": %s,\n"
        "  \"detected_displays\": %d,\n"
        "  \"ddc_monitors\": %d,\n"
        "  \"working_set_kb\": %llu,\n"
        "  \"private_kb\": %llu,\n"
        "  \"displays_detected_ok\": %s,\n"
        "  \"friendly_names_ok\": %s,\n"
        "  \"oled_lut_math_ok\": %s,\n"
        "  \"eight_modes_ok\": %s,\n"
        "  \"veil_bounds_exact_ok\": %s,\n"
        "  \"veil_ex_styles_ok\": %s,\n"
        "  \"veil_capture_exclude_ok\": %s,\n"
        "  \"veil_click_through_ok\": %s,\n"
        "  \"veil_zero_focus_steal_ok\": %s,\n"
        "  \"osd_pill_noactivate_ok\": %s,\n"
        "  \"keep_awake_api_ok\": %s,\n"
        "  \"crash_recovery_guard_ok\": %s,\n"
        "  \"hotkeys_register_ok\": %s,\n"
        "  \"cli_and_scr_parse_ok\": %s,\n"
        "  \"flyout_instantiation_ok\": %s,\n"
        "  \"low_memory_ok\": %s\n"
        "}\n",
        bstr(allPassed), detectedCount, ddcCount,
        static_cast<unsigned long long>(wsKb), static_cast<unsigned long long>(privKb),
        bstr(displaysDetectedOk), bstr(friendlyNamesOk), bstr(oledLutMathOk), bstr(eightModesOk),
        bstr(veilBoundsExactOk), bstr(veilExStylesOk), bstr(veilCaptureExcludeOk), bstr(veilClickThroughOk),
        bstr(veilZeroFocusStealOk), bstr(osdPillNoActivateOk), bstr(keepAwakeApiOk), bstr(crashRecoveryGuardOk),
        bstr(hotkeysRegisterOk), bstr(cliAndScrParseOk), bstr(flyoutInstantiationOk), bstr(lowMemoryOk));

    WriteStdoutUtf8(out);
    return allPassed ? 0 : 1;
}

} // namespace LumaMode

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    using namespace LumaMode;

    // Per-Monitor V2 DPI awareness
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        typedef BOOL(WINAPI* SetDpiCtxFn)(HANDLE);
        auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
        if (!fn || !fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)))) {
            SetProcessDPIAware();
        }
    }

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    CliOptions opt = ParseCliOptions(argc, argv);
    if (argv) LocalFree(argv);

    DisplayEngine engine;

    if (opt.mode == RunMode::Version) {
        WriteStdoutUtf8(WideToUtf8(kVersionString) + "\n");
        return 0;
    }
    if (opt.mode == RunMode::Help) {
        PrintHelp();
        return 0;
    }
    if (opt.mode == RunMode::Status) return RunStatus(engine);
    if (opt.mode == RunMode::Restore) return RunRestore(engine);
    if (opt.mode == RunMode::MonitorsOff) return RunMonitorsOff(engine);
    if (opt.mode == RunMode::Apply) return RunApply(engine, opt);
    if (opt.mode == RunMode::SelfTest) return RunSelfTest();
    if (opt.mode == RunMode::RenderPreview) {
        HICON icon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
        RegisterUiWindowClasses(hInst, icon);
        auto displays = engine.ProbeDisplays();
        AppState st = engine.LoadAppState(engine.GetPrimaryHdrState());
        bool ok = RenderFlyoutPreviewPng(hInst, st, displays, engine.IsNvApiAvailable(), opt.renderPreviewPath);
        WriteStdoutUtf8(ok ? ("Rendered preview: " + WideToUtf8(opt.renderPreviewPath) + "\n") : "Preview render failed\n");
        return ok ? 0 : 1;
    }
    if (opt.mode == RunMode::Preview) {
        HICON icon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
        RegisterUiWindowClasses(hInst, icon);
        return RunPreviewLoop(hInst, opt.previewParentHwnd);
    }
    if (opt.mode == RunMode::Config) {
        HICON icon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
        RegisterUiWindowClasses(hInst, icon);
        return RunConfigDialog(hInst, engine);
    }

    // Single-instance check
    HANDLE singleMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (!singleMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (singleMutex) CloseHandle(singleMutex);
        HWND existing = FindWindowW(kSinkClassName, L"LumaModeSink");
        if (existing) {
            if (opt.dpmsOff) PostMessageW(existing, WM_APP_IPC, kIpcDpmsOff, 0);
            else if (opt.explicitBlackoutArg || opt.mode == RunMode::Blackout) PostMessageW(existing, WM_APP_IPC, kIpcBlackoutOn, 0);
            else if (opt.mode == RunMode::Flyout) PostMessageW(existing, WM_APP_IPC, kIpcFlyout, 0);
        }
        return 0;
    }

    // Optional compatibility mutex + event for GameBoost.bat (non-fatal if denied)
    HANDLE legacyMutex = CreateMutexW(nullptr, FALSE, kLegacyMutexName);
    HANDLE legacyShowEvent = CreateEventW(nullptr, FALSE, FALSE, kLegacyShowEventName);

    HICON appIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
    RegisterUiWindowClasses(hInst, appIcon);

    WNDCLASSEXW sinkWc{};
    sinkWc.cbSize = sizeof(sinkWc);
    sinkWc.lpfnWndProc = SinkWndProc;
    sinkWc.hInstance = hInst;
    sinkWc.lpszClassName = kSinkClassName;
    RegisterClassExW(&sinkWc);

    HWND sinkHwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kSinkClassName, L"LumaModeSink", WS_POPUP,
        0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);

    AppController app;
    app.hInst = hInst;
    app.appIcon = appIcon;
    app.sinkHwnd = sinkHwnd;
    app.msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    app.engine = &engine;
    app.displays = engine.ProbeDisplays();
    app.nvApiAvail = engine.IsNvApiAvailable();
    bool liveHdr = engine.GetPrimaryHdrState();
    app.state = engine.LoadAppState(liveHdr);
    if (!opt.useDdc) app.state.useDdc = false;
    if (!opt.excludeFromCapture) app.state.excludeFromCapture = false;
    if (!opt.keepAwake) app.state.keepAwake = false;
    app.opacityPercent = opt.opacityPercent;

    SetWindowLongPtrW(sinkHwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));
    app.RegisterHotkeys();
    app.AddOrRestoreTrayIcon();

    if (app.state.keepAwake) {
        app.RefreshKeepAwake();
        SetTimer(sinkHwnd, kTimerKeepAwake, 30000, nullptr);
    }

    if (opt.mode == RunMode::Blackout) {
        app.SetBlackout(true, !opt.silent);
        if (opt.dpmsOff) app.TriggerDpmsMonitorOff();
    } else {
        struct InitJob { DisplayEngine* eng; AppState st; bool liveHdr; };
        auto* ij = new InitJob{ &engine, app.state, liveHdr };
        HANDLE th = CreateThread(nullptr, 65536, [](LPVOID lp) -> DWORD {
            auto* j = static_cast<InitJob*>(lp);
            if (j->st.hdrEnabled != j->liveHdr) {
                j->eng->SetHdrAndLevelsSync(
                    j->st.hdrEnabled, j->st.primaryBrightness, j->st.secondaryBrightness,
                    j->st.contrast, j->st.vibrance, j->st.blackDepth, j->st.antiBlue,
                    j->st.useDdc, j->st.syncAutoHdr);
            } else {
                j->eng->QueueLutPreviewAsync(
                    j->st.hdrEnabled, j->st.primaryBrightness, j->st.secondaryBrightness,
                    j->st.blackDepth, j->st.antiBlue);
                if (j->st.useCustomBrightness) {
                    j->eng->QueueHardwareSyncAsync(
                        j->st.hdrEnabled, j->st.primaryBrightness, j->st.secondaryBrightness,
                        j->st.contrast, j->st.vibrance, j->st.blackDepth, j->st.antiBlue, j->st.useDdc);
                }
            }
            delete j;
            TrimProcessMemory();
            return 0;
        }, ij, 0, nullptr);
        if (th) CloseHandle(th);

        if (opt.mode == RunMode::Flyout) app.ShowFlyout();
    }

    // Trim working set immediately after startup so idle tray usage starts < 1 MB
    TrimProcessMemory();

    // Event loop supporting both Win32 messages AND legacy GameBoost show event with 0 extra threads
    MSG msg{};
    bool runningLoop = true;
    while (runningLoop) {
        if (legacyShowEvent) {
            DWORD waitRes = MsgWaitForMultipleObjects(1, &legacyShowEvent, FALSE, INFINITE, QS_ALLINPUT);
            if (waitRes == WAIT_OBJECT_0) {
                app.ShowFlyout();
                continue;
            }
        } else {
            WaitMessage();
        }
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                runningLoop = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    app.ExitAndRestore();
    if (sinkHwnd && IsWindow(sinkHwnd)) DestroyWindow(sinkHwnd);
    if (legacyShowEvent) CloseHandle(legacyShowEvent);
    if (legacyMutex) CloseHandle(legacyMutex);
    ReleaseMutex(singleMutex);
    CloseHandle(singleMutex);
    return 0;
}
