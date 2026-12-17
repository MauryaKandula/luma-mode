#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shellapi.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <psapi.h>

#include <cstdint>
#include <string>
#include <vector>

namespace LumaMode {

static constexpr const wchar_t* kVersionString = L"LumaMode v2.1.0";
static constexpr const wchar_t* kSinkClassName = L"LumaModeSink_v2";
static constexpr const wchar_t* kVeilClassName = L"LumaModeVeil_v2";
static constexpr const wchar_t* kOsdClassName = L"LumaModeOsd_v2";
static constexpr const wchar_t* kFlyoutClassName = L"LumaModeFlyout_v2";
static constexpr const wchar_t* kPreviewClassName = L"LumaModePreview_v2";
static constexpr const wchar_t* kConfigClassName = L"LumaModeConfig_v2";

static constexpr const wchar_t* kMutexName = L"Local\\LumaMode_SingleInstance_v2";
static constexpr const wchar_t* kLegacyMutexName = L"Global\\UltimateGamingOsdBrightnessTray";
static constexpr const wchar_t* kLegacyShowEventName = L"Global\\UltimateGamingOsdBrightnessShow";

static constexpr UINT WM_TRAYICON = WM_APP + 10;
static constexpr UINT WM_APP_IPC = WM_APP + 11;

static constexpr int kIpcFlyout = 1;
static constexpr int kIpcToggleBlackout = 2;
static constexpr int kIpcBlackoutOn = 3;
static constexpr int kIpcDpmsOff = 4;
static constexpr int kIpcExitRestore = 5;

static constexpr BYTE kVcpBrightness = 0x10;
static constexpr BYTE kVcpContrast = 0x12;
static constexpr BYTE kVcpRedGain = 0x16;
static constexpr BYTE kVcpGreenGain = 0x18;
static constexpr BYTE kVcpBlueGain = 0x1A;
static constexpr BYTE kVcpPowerMode = 0xD6;
static constexpr DWORD kPowerOn = 1;
static constexpr DWORD kPowerDpmOff = 4;
static constexpr LPARAM kMonitorOff = 2;
static constexpr LPARAM kMonitorOn = -1;

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif
#ifndef WDA_NONE
#define WDA_NONE 0x00000000
#endif

// Custom Win11 CCD structs prefixed with LM_ to avoid SDK wingdi.h collisions
#pragma pack(push, 1)
struct LM_DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 value;
    INT32 colorEncoding;
    INT32 bitsPerColorChannel;
    INT32 activeColorMode;
};

struct LM_DISPLAYCONFIG_SET_HDR_STATE {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 enableHdr;
};

struct LM_DISPLAYCONFIG_SET_WCG_STATE {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 enableWcg;
};

struct LM_DISPLAYCONFIG_SET_SDR_WHITE_LEVEL {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 sdrWhiteLevel;
    BYTE finalValue;
    BYTE pad1;
    BYTE pad2;
    BYTE pad3;
};
#pragma pack(pop)

struct ViewingModePreset {
    const wchar_t* id;
    const wchar_t* name;
    const wchar_t* line1;
    const wchar_t* line2;
    bool hdr;
    int priBri;
    int secBri;
    int blackDepth;
    int antiBlue;
    int contrast;
    int vibrance;
    const wchar_t* menuText;
};

inline const ViewingModePreset* GetAllPresets(int& count) {
    static const ViewingModePreset kPresets[8] = {
        { L"HDR_CINEMA",    L"HDR Cinema / Game", L"1. HDR Cinema",   L"/ Game", true,  68, 50, 12,  6, 70, 51, L"1. HDR Cinema / Game (HDR ON | 68% | Depth 12%)" },
        { L"HDR_VIVID",     L"HDR Vivid Peak",    L"2. HDR Vivid",    L"Peak",   true,  82, 55, 14,  5, 72, 53, L"2. HDR Vivid Peak (HDR ON | 82% | Pop 53%)" },
        { L"HDR_DARK",      L"HDR Dark Room",     L"3. HDR Dark",     L"Room",   true,  38, 28, 16, 10, 68, 50, L"3. HDR Dark Room (HDR ON | 38% | Depth 16%)" },
        { L"4K_RAW",        L"4K Raw SDR",        L"4. 4K Raw",       L"SDR",    false, 75, 52,  8,  5, 70, 50, L"4. 4K Raw SDR (HDR OFF | 75% | Raw 50%)" },
        { L"OLED_NATURAL",  L"Natural OLED SDR",  L"5. Natural OLED", L"SDR",    false, 68, 48, 16,  7, 71, 50, L"5. Natural OLED SDR (HDR OFF | 68% | Depth 16%)" },
        { L"COMFORT_DAILY", L"Daily Comfort SDR", L"6. Daily Comfort",L"SDR",    false, 56, 42,  6, 10, 69, 50, L"6. Daily Comfort SDR (HDR OFF | 56% | Warm 10%)" },
        { L"EYECARE_WARM",  L"Eye Care Warm SDR", L"7. Eye Care Warm",L"SDR",    false, 42, 32,  5, 18, 67, 50, L"7. Eye Care Warm SDR (HDR OFF | 42% | Warm 18%)" },
        { L"MIDNIGHT_DARK", L"Midnight Dark SDR", L"8. Midnight Dark",L"SDR",    false, 24, 18, 14, 12, 66, 50, L"8. Midnight Dark SDR (HDR OFF | 24% | Depth 14%)" }
    };
    count = 8;
    return kPresets;
}

inline const ViewingModePreset* FindPreset(const std::wstring& q) {
    if (q.empty()) return nullptr;
    int n = 0;
    const ViewingModePreset* all = GetAllPresets(n);
    for (int i = 0; i < n; ++i) {
        if (_wcsicmp(all[i].id, q.c_str()) == 0 || _wcsicmp(all[i].name, q.c_str()) == 0) {
            return &all[i];
        }
    }
    return nullptr;
}

struct AppState {
    bool useCustomBrightness = false;
    bool hdrEnabled = true;
    std::wstring activePresetName = L"HDR Cinema / Game";
    int primaryBrightness = 68;
    int secondaryBrightness = 50;
    int blackDepth = 12;
    int antiBlue = 6;
    int contrast = 70;
    int vibrance = 51;
    bool keepAwake = true;
    bool excludeFromCapture = true;
    bool useDdc = true;
    bool syncAutoHdr = true;
    std::wstring updatedAt;

    void Clamp() {
        auto clampInt = [](int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); };
        primaryBrightness = clampInt(primaryBrightness, 0, 100);
        secondaryBrightness = clampInt(secondaryBrightness, 0, 100);
        blackDepth = clampInt(blackDepth, 0, 35);
        antiBlue = clampInt(antiBlue, 0, 25);
        contrast = clampInt(contrast, 40, 90);
        vibrance = clampInt(vibrance, 45, 68);
        if (activePresetName.empty()) {
            activePresetName = hdrEnabled ? L"HDR Cinema / Game" : L"Natural OLED SDR";
        }
    }
};

struct SavedMonitorEntry {
    std::wstring key;
    std::wstring deviceName;
    int physicalIndex = 0;
    std::wstring description;
    DWORD minBrightness = 0;
    DWORD originalBrightness = 75;
    DWORD maxBrightness = 100;
};

struct SavedBrightnessState {
    bool active = false;
    std::wstring savedAtUtc;
    std::vector<SavedMonitorEntry> monitors;
};

struct DisplaySnapshot {
    std::wstring deviceName;
    std::wstring friendlyName;
    bool isPrimary = false;
    RECT bounds{};
    double refreshHz = 60.0;
    bool hdrSupported = false;
    bool hdrActive = false;
    UINT32 sdrWhiteLevel = 1000;
    bool ddcSupported = false;
    std::wstring ddcKey;
    std::wstring physicalDescription;
    DWORD minBrightness = 0;
    DWORD currentBrightness = 0;
    DWORD maxBrightness = 100;
};

enum class RunMode {
    Flyout,
    Tray,
    Blackout,
    MonitorsOff,
    Restore,
    Status,
    SelfTest,
    Config,
    Preview,
    RenderPreview,
    Version,
    Help,
    Apply
};

struct CliOptions {
    RunMode mode = RunMode::Tray;
    bool dpmsOff = false;
    int opacityPercent = 100;
    bool useDdc = true;
    bool excludeFromCapture = true;
    bool keepAwake = true;
    bool silent = false;
    bool explicitBlackoutArg = false;
    std::wstring presetArg;
    std::wstring hdrArg;
    int brightnessArg = -1;
    std::wstring renderPreviewPath;
    HWND previewParentHwnd = nullptr;
    HWND configOwnerHwnd = nullptr;
};

inline void TrimProcessMemory() {
    HANDLE hProc = GetCurrentProcess();
    EmptyWorkingSet(hProc);
    SetProcessWorkingSetSize(hProc, static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

// Engine API (DisplayEngine.cpp)
class DisplayEngine {
public:
    explicit DisplayEngine(const std::wstring& stateDirOverride = L"");
    ~DisplayEngine();

    const std::wstring& AppStatePath() const { return appStatePath_; }
    const std::wstring& BlackoutStatePath() const { return blackoutStatePath_; }

    std::vector<DisplaySnapshot> ProbeDisplays();
    bool GetPrimaryHdrState();
    bool IsNvApiAvailable();

    AppState LoadAppState(bool liveHdrFallback);
    void SaveAppState(AppState& state);

    static void BuildOledAntiBlueRamp(int brightnessPct, int blackDepthPct, int antiBluePct, uint16_t outRamp[768]);
    static void BuildOledDarkRamp(double gamma, double toeBoost, double toeSpan, double whitePoint, uint16_t outRamp[768]);

    void QueueLutPreviewAsync(bool hdrActive, int priBri, int secBri, int blackDepth, int antiBlue);
    void QueueHardwareSyncAsync(bool hdrActive, int priBri, int secBri, int contrast, int vibrance, int blackDepth, int antiBlue, bool useDdc);
    bool SetHdrAndLevelsSync(bool enableHdr, int priBri, int secBri, int contrast, int vibrance, int blackDepth, int antiBlue, bool useDdc, bool syncAutoHdr);

    bool HasPendingBlackoutRecovery();
    bool LoadBlackoutStateFile(SavedBrightnessState& outState);
    int DimAllMonitorsForBlackout(bool dryRun);
    int RestoreBlackoutMonitors(bool dryRun);
    int WakeAllMonitors();
    int SetMonitorsDpmPowerMode(DWORD mode);

private:
    std::wstring appStatePath_;
    std::wstring blackoutStatePath_;

    CRITICAL_SECTION blackoutCs_{};
    CRITICAL_SECTION workerCs_{};
    bool workerRunning_ = false;
    bool workerPending_ = false;
    bool nextFullSync_ = false;
    bool nextHdr_ = false;
    int nextPri_ = -1;
    int nextSec_ = -1;
    int nextCon_ = -1;
    int nextVib_ = -1;
    int nextDepth_ = -1;
    int nextBlue_ = -1;
    bool nextUseDdc_ = true;

    int lastPriBri_ = 68;
    int lastSecBri_ = 50;
    int lastBlackDepth_ = 12;
    int lastAntiBlue_ = 6;
    int nvApiAvailCache_ = -1;

    static DWORD WINAPI WorkerProc(LPVOID param);
    void ApplyLutCore(bool hdrActive, int priBri, int secBri, int blackDepth, int antiBlue, bool persistSdrWhite);
    void ApplyFullHardwareCore(bool hdrActive, int priBri, int secBri, int contrast, int vibrance, int blackDepth, int antiBlue, bool useDdc);
    void SetPrimarySdrWhiteOnlyFast(int priBriPct, bool persistFinalValue);
    void ApplyNvApiVibrance(int targetPriVib);
    void SyncAutoHdrPreference(bool enableHdr);
    int ApplyDdcBrightnessTargets(const std::vector<std::pair<std::wstring, DWORD>>& targets);
};

// UI Windows API (UiWindows.cpp)
struct FlyoutCallbacks {
    void* ctx = nullptr;
    void (*onToggleHdr)(void* ctx) = nullptr;
    void (*onSelectMode)(void* ctx, const ViewingModePreset* preset) = nullptr;
    void (*onSlidersChanged)(void* ctx, int pri, int sec, int depth, int blue, int vib) = nullptr;
    void (*onResetMode)(void* ctx) = nullptr;
    void (*onToggleBlackout)(void* ctx) = nullptr;
    void (*onMonitorsOff)(void* ctx) = nullptr;
    void (*onToggleKeepAwake)(void* ctx, bool on) = nullptr;
    void (*onToggleCaptureBypass)(void* ctx, bool on) = nullptr;
    void (*onToggleStartup)(void* ctx, bool on) = nullptr;
    void (*onClosed)(void* ctx) = nullptr;
};

void RegisterUiWindowClasses(HINSTANCE hInst, HICON appIcon);
HWND CreateVeilWindow(HINSTANCE hInst, const RECT& bounds, BYTE alpha, bool excludeCapture, bool showHint);
HWND CreateOrUpdateOsdPill(HINSTANCE hInst, HWND existing, const std::wstring& caption, int percent, bool hdrActive);
HWND CreateFlyoutWindow(
    HINSTANCE hInst,
    const AppState& state,
    const std::vector<DisplaySnapshot>& displays,
    bool nvApiAvail,
    bool blackoutActive,
    bool startupEnabled,
    const FlyoutCallbacks& cb,
    bool showAndActivate);
void UpdateFlyoutWindow(
    HWND hwnd,
    const AppState& state,
    const std::vector<DisplaySnapshot>& displays,
    bool nvApiAvail,
    bool blackoutActive,
    bool startupEnabled);
bool RenderFlyoutPreviewPng(
    HINSTANCE hInst,
    const AppState& state,
    const std::vector<DisplaySnapshot>& displays,
    bool nvApiAvail,
    const std::wstring& outPath);
int RunPreviewLoop(HINSTANCE hInst, HWND parentHwnd);
int RunConfigDialog(HINSTANCE hInst, DisplayEngine& engine);

// Self-Test & Console helpers (TrayAndMain.cpp)
CliOptions ParseCliOptions(int argc, wchar_t** argv);
void WriteStdoutUtf8(const std::string& text);
std::string WideToUtf8(const std::wstring& w);
std::wstring Utf8ToWide(const std::string& s);
int RunSelfTest();

} // namespace LumaMode
