#include "LumaMode.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace LumaMode {

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return std::string();
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &out[0], len, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return std::wstring();
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], len);
    return out;
}

namespace {

std::wstring GetLocalAppDataDir() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        return std::wstring(buf, n);
    }
    return L".";
}

void EnsureDirExists(const std::wstring& filePath) {
    size_t pos = filePath.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return;
    std::wstring dir = filePath.substr(0, pos);
    for (size_t i = 0; i < dir.size(); ++i) {
        if (dir[i] == L'\\' || dir[i] == L'/') {
            if (i > 2) {
                std::wstring sub = dir.substr(0, i);
                CreateDirectoryW(sub.c_str(), nullptr);
            }
        }
    }
    CreateDirectoryW(dir.c_str(), nullptr);
}

bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD readBytes = 0;
    BOOL ok = ReadFile(h, &out[0], static_cast<DWORD>(sz.QuadPart), &readBytes, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    out.resize(readBytes);
    // Strip UTF-8 BOM if present
    if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF &&
        static_cast<unsigned char>(out[1]) == 0xBB && static_cast<unsigned char>(out[2]) == 0xBF) {
        out.erase(0, 3);
    }
    return true;
}

bool WriteFileAtomicUtf8(const std::wstring& path, const std::string& content) {
    EnsureDirExists(path);
    wchar_t tmpBuf[MAX_PATH + 32] = {};
    _snwprintf_s(tmpBuf, _TRUNCATE, L"%s.tmp.%lu", path.c_str(), GetCurrentProcessId());
    HANDLE h = CreateFileW(tmpBuf, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
    FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok || written != content.size()) {
        DeleteFileW(tmpBuf);
        return false;
    }
    if (!MoveFileExW(tmpBuf, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpBuf);
        return false;
    }
    return true;
}

std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\"') out += "\\\"";
        else if (c == '\r') out += "\\r";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

std::string UnescapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[i + 1];
            if (n == '\\' || n == '\"' || n == '/') { out += n; ++i; continue; }
            if (n == 'n') { out += '\n'; ++i; continue; }
            if (n == 'r') { out += '\r'; ++i; continue; }
            if (n == 't') { out += '\t'; ++i; continue; }
        }
        out += s[i];
    }
    return out;
}

bool JsonFindKeyValuePos(const std::string& json, const std::string& key, size_t startPos, size_t endPos, size_t& outValPos) {
    std::string pat = "\"" + key + "\"";
    size_t pos = json.find(pat, startPos);
    if (pos == std::string::npos || pos >= endPos) return false;
    size_t colon = json.find(':', pos + pat.size());
    if (colon == std::string::npos || colon >= endPos) return false;
    size_t p = colon + 1;
    while (p < endPos && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) ++p;
    if (p >= endPos) return false;
    outValPos = p;
    return true;
}

bool JsonGetBool(const std::string& json, const std::string& key, size_t startPos, size_t endPos, bool& outVal) {
    size_t p = 0;
    if (!JsonFindKeyValuePos(json, key, startPos, endPos, p)) return false;
    if (json.compare(p, 4, "true") == 0) { outVal = true; return true; }
    if (json.compare(p, 5, "false") == 0) { outVal = false; return true; }
    return false;
}

bool JsonGetInt(const std::string& json, const std::string& key, size_t startPos, size_t endPos, int& outVal) {
    size_t p = 0;
    if (!JsonFindKeyValuePos(json, key, startPos, endPos, p)) return false;
    char* endPtr = nullptr;
    long v = std::strtol(json.c_str() + p, &endPtr, 10);
    if (endPtr == json.c_str() + p) return false;
    outVal = static_cast<int>(v);
    return true;
}

bool JsonGetString(const std::string& json, const std::string& key, size_t startPos, size_t endPos, std::string& outVal) {
    size_t p = 0;
    if (!JsonFindKeyValuePos(json, key, startPos, endPos, p)) return false;
    if (json[p] != '\"') return false;
    ++p;
    std::string raw;
    while (p < endPos) {
        if (json[p] == '\\' && p + 1 < endPos) {
            raw += json[p];
            raw += json[p + 1];
            p += 2;
            continue;
        }
        if (json[p] == '\"') break;
        raw += json[p++];
    }
    outVal = UnescapeJson(raw);
    return true;
}

std::wstring GetUtcIsoNow() {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    wchar_t buf[64] = {};
    _snwprintf_s(buf, _TRUNCATE, L"%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return buf;
}

struct CcdMeta {
    std::wstring friendlyName;
    double refreshHz = 60.0;
    bool hdrSupported = false;
    bool hdrActive = false;
    UINT32 sdrWhiteLevel = 1000;
};

struct MonitorEnumCtx {
    std::vector<std::pair<std::wstring, CcdMeta>>* ccd;
    std::vector<DisplaySnapshot>* out;
};

BOOL CALLBACK ProbeMonitorEnumProc(HMONITOR hMon, HDC, LPRECT, LPARAM dwData) {
    auto* ctx = reinterpret_cast<MonitorEnumCtx*>(dwData);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMon, &mi)) return TRUE;

    DisplaySnapshot snap;
    snap.deviceName = mi.szDevice;
    snap.isPrimary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    snap.bounds = mi.rcMonitor;
    snap.friendlyName = snap.deviceName;

    for (const auto& kv : *ctx->ccd) {
        if (_wcsicmp(kv.first.c_str(), mi.szDevice) == 0) {
            snap.friendlyName = kv.second.friendlyName;
            snap.refreshHz = kv.second.refreshHz;
            snap.hdrSupported = kv.second.hdrSupported;
            snap.hdrActive = kv.second.hdrActive;
            snap.sdrWhiteLevel = kv.second.sdrWhiteLevel;
            break;
        }
    }

    DWORD count = 0;
    if (GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, &count) && count > 0) {
        std::vector<PHYSICAL_MONITOR> arr(count);
        if (GetPhysicalMonitorsFromHMONITOR(hMon, count, arr.data())) {
            snap.physicalDescription = arr[0].szPhysicalMonitorDescription;
            while (!snap.physicalDescription.empty() && snap.physicalDescription.back() == L' ') {
                snap.physicalDescription.pop_back();
            }
            snap.ddcKey = snap.deviceName + L"#0";
            DWORD minB = 0, curB = 0, maxB = 0;
            if (GetMonitorBrightness(arr[0].hPhysicalMonitor, &minB, &curB, &maxB)) {
                snap.ddcSupported = true;
                snap.minBrightness = minB;
                snap.currentBrightness = curB;
                snap.maxBrightness = maxB;
            }
            DestroyPhysicalMonitors(count, arr.data());
        }
    }

    ctx->out->push_back(snap);
    return TRUE;
}

typedef void* (*NvQueryInterfaceFn)(unsigned int id);
typedef int (*NvInitFn)();
typedef int (*NvEnumDispFn)(int idx, void** handle);
typedef int (*NvGetDispNameFn)(void* handle, char* name);
typedef int (*NvDvcInfoFn)(void* handle, unsigned int outputId, void* info);

bool ApplyGammaRampSafe(HDC dc, const uint16_t desired[768]) {
    if (!dc || !desired) return false;
    if (SetDeviceGammaRamp(dc, const_cast<uint16_t*>(desired))) return true;

    uint16_t safeRef[768] = {};
    DisplayEngine::BuildOledDarkRamp(2.20, 0.05, 0.12, 0.65, safeRef);
    const double alphas[4] = { 0.25, 0.50, 0.75, 1.00 };
    uint16_t trial[768] = {};
    for (double alpha : alphas) {
        for (int ch = 0; ch < 3; ++ch) {
            int off = ch * 256;
            int zeroIdx = (ch == 2 && desired[513] == 0) ? 1 : 0;
            for (int i = 0; i < 256; ++i) {
                int v = static_cast<int>(std::lround(desired[off + i] * (1.0 - alpha) + safeRef[off + i] * alpha));
                if (i <= zeroIdx) v = 0;
                else if (v < trial[off + i - 1]) v = trial[off + i - 1];
                if (v < 0) v = 0;
                if (v > 65535) v = 65535;
                trial[off + i] = static_cast<uint16_t>(v);
            }
        }
        if (SetDeviceGammaRamp(dc, trial)) return true;
    }
    return false;
}

} // namespace

DisplayEngine::DisplayEngine(const std::wstring& stateDirOverride) {
    InitializeCriticalSection(&blackoutCs_);
    InitializeCriticalSection(&workerCs_);
    std::wstring baseDir = stateDirOverride.empty() ? (GetLocalAppDataDir() + L"\\LumaMode") : stateDirOverride;
    appStatePath_ = baseDir + L"\\state.json";
    blackoutStatePath_ = baseDir + L"\\saved_brightness.json";
}

DisplayEngine::~DisplayEngine() {
    DeleteCriticalSection(&workerCs_);
    DeleteCriticalSection(&blackoutCs_);
}

std::vector<DisplaySnapshot> DisplayEngine::ProbeDisplays() {
    std::vector<std::pair<std::wstring, CcdMeta>> ccd;
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) == ERROR_SUCCESS && paths > 0) {
        std::vector<DISPLAYCONFIG_PATH_INFO> pathArr(paths);
        std::vector<DISPLAYCONFIG_MODE_INFO> modeArr(modes);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, pathArr.data(), &modes, modeArr.data(), nullptr) == ERROR_SUCCESS) {
            for (UINT32 i = 0; i < paths; ++i) {
                DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};
                src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
                src.header.size = sizeof(src);
                src.header.adapterId = pathArr[i].sourceInfo.adapterId;
                src.header.id = pathArr[i].sourceInfo.id;
                if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS || src.viewGdiDeviceName[0] == L'\0') continue;

                DISPLAYCONFIG_TARGET_DEVICE_NAME tgt{};
                tgt.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
                tgt.header.size = sizeof(tgt);
                tgt.header.adapterId = pathArr[i].targetInfo.adapterId;
                tgt.header.id = pathArr[i].targetInfo.id;
                DisplayConfigGetDeviceInfo(&tgt.header);

                LM_DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 aci{};
                aci.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(15);
                aci.header.size = sizeof(aci);
                aci.header.adapterId = pathArr[i].targetInfo.adapterId;
                aci.header.id = pathArr[i].targetInfo.id;
                LONG aciOk = DisplayConfigGetDeviceInfo(&aci.header);

                DISPLAYCONFIG_SDR_WHITE_LEVEL sdr{};
                sdr.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;
                sdr.header.size = sizeof(sdr);
                sdr.header.adapterId = pathArr[i].targetInfo.adapterId;
                sdr.header.id = pathArr[i].targetInfo.id;
                LONG sdrOk = DisplayConfigGetDeviceInfo(&sdr.header);

                CcdMeta m;
                m.friendlyName = (tgt.monitorFriendlyDeviceName[0] != L'\0') ? tgt.monitorFriendlyDeviceName : src.viewGdiDeviceName;
                while (!m.friendlyName.empty() && m.friendlyName.back() == L' ') m.friendlyName.pop_back();
                if (pathArr[i].targetInfo.refreshRate.Denominator != 0) {
                    m.refreshHz = static_cast<double>(pathArr[i].targetInfo.refreshRate.Numerator) /
                                  static_cast<double>(pathArr[i].targetInfo.refreshRate.Denominator);
                }
                if (aciOk == ERROR_SUCCESS) {
                    m.hdrSupported = (aci.value & 0x10) != 0;
                    m.hdrActive = (aci.activeColorMode == 2) || ((aci.value & 0x20) != 0);
                }
                m.sdrWhiteLevel = (sdrOk == ERROR_SUCCESS && sdr.SDRWhiteLevel > 0) ? sdr.SDRWhiteLevel : 1000u;

                bool dup = false;
                for (const auto& kv : ccd) {
                    if (_wcsicmp(kv.first.c_str(), src.viewGdiDeviceName) == 0) { dup = true; break; }
                }
                if (!dup) ccd.emplace_back(src.viewGdiDeviceName, m);
            }
        }
    }

    std::vector<DisplaySnapshot> results;
    MonitorEnumCtx ctx{ &ccd, &results };
    EnumDisplayMonitors(nullptr, nullptr, ProbeMonitorEnumProc, reinterpret_cast<LPARAM>(&ctx));

    std::sort(results.begin(), results.end(), [](const DisplaySnapshot& a, const DisplaySnapshot& b) {
        if (a.isPrimary != b.isPrimary) return a.isPrimary;
        return _wcsicmp(a.deviceName.c_str(), b.deviceName.c_str()) < 0;
    });
    return results;
}

bool DisplayEngine::GetPrimaryHdrState() {
    auto displays = ProbeDisplays();
    for (const auto& d : displays) {
        if (d.isPrimary && d.hdrSupported) return d.hdrActive;
    }
    for (const auto& d : displays) {
        if (d.hdrSupported && d.hdrActive) return true;
    }
    return false;
}

bool DisplayEngine::IsNvApiAvailable() {
    if (nvApiAvailCache_ >= 0) return nvApiAvailCache_ == 1;
    bool ok = false;
    HMODULE mod = LoadLibraryW(L"nvapi64.dll");
    if (mod) {
        auto qi = reinterpret_cast<NvQueryInterfaceFn>(GetProcAddress(mod, "nvapi_QueryInterface"));
        if (qi) {
            auto init = reinterpret_cast<NvInitFn>(qi(0x0150E828));
            if (init && init() == 0) ok = true;
        }
        FreeLibrary(mod);
    }
    nvApiAvailCache_ = ok ? 1 : 0;
    return ok;
}

AppState DisplayEngine::LoadAppState(bool liveHdrFallback) {
    AppState s;
    s.hdrEnabled = liveHdrFallback;
    s.activePresetName = liveHdrFallback ? L"HDR Cinema / Game" : L"Natural OLED SDR";
    s.secondaryBrightness = liveHdrFallback ? 50 : 48;
    s.blackDepth = liveHdrFallback ? 12 : 16;
    s.antiBlue = liveHdrFallback ? 6 : 7;
    s.contrast = liveHdrFallback ? 70 : 71;
    s.vibrance = liveHdrFallback ? 51 : 50;

    std::string raw;
    bool fromLegacy = false;
    if (!ReadFileUtf8(appStatePath_, raw)) {
        std::wstring legacyPath = GetLocalAppDataDir() + L"\\UltimateGamingEngine\\brightness_state.json";
        if (ReadFileUtf8(legacyPath, raw)) {
            fromLegacy = true;
        }
    }

    if (!raw.empty()) {
        size_t n = raw.size();
        JsonGetBool(raw, "UseCustomBrightness", 0, n, s.useCustomBrightness);
        JsonGetBool(raw, "HdrEnabled", 0, n, s.hdrEnabled);
        std::string tmp;
        if (JsonGetString(raw, "ActivePresetName", 0, n, tmp) && !tmp.empty()) s.activePresetName = Utf8ToWide(tmp);
        JsonGetInt(raw, "PrimaryBrightness", 0, n, s.primaryBrightness);
        JsonGetInt(raw, "SecondaryBrightness", 0, n, s.secondaryBrightness);
        JsonGetInt(raw, "BlackDepth", 0, n, s.blackDepth);
        JsonGetInt(raw, "AntiBlue", 0, n, s.antiBlue);
        JsonGetInt(raw, "Contrast", 0, n, s.contrast);
        JsonGetInt(raw, "Vibrance", 0, n, s.vibrance);
        JsonGetBool(raw, "KeepAwake", 0, n, s.keepAwake);
        JsonGetBool(raw, "ExcludeFromCapture", 0, n, s.excludeFromCapture);
        JsonGetBool(raw, "UseDdc", 0, n, s.useDdc);
        JsonGetBool(raw, "SyncAutoHdr", 0, n, s.syncAutoHdr);
        s.Clamp();
        if (fromLegacy) SaveAppState(s);
    }

    lastPriBri_ = s.primaryBrightness;
    lastSecBri_ = s.secondaryBrightness;
    lastBlackDepth_ = s.blackDepth;
    lastAntiBlue_ = s.antiBlue;
    return s;
}

void DisplayEngine::SaveAppState(AppState& state) {
    state.Clamp();
    state.updatedAt = GetUtcIsoNow();
    char buf[1024] = {};
    _snprintf_s(buf, _TRUNCATE,
        "{\n"
        "  \"UseCustomBrightness\": %s,\n"
        "  \"HdrEnabled\": %s,\n"
        "  \"ActivePresetName\": \"%s\",\n"
        "  \"PrimaryBrightness\": %d,\n"
        "  \"SecondaryBrightness\": %d,\n"
        "  \"BlackDepth\": %d,\n"
        "  \"AntiBlue\": %d,\n"
        "  \"Contrast\": %d,\n"
        "  \"Vibrance\": %d,\n"
        "  \"KeepAwake\": %s,\n"
        "  \"ExcludeFromCapture\": %s,\n"
        "  \"UseDdc\": %s,\n"
        "  \"SyncAutoHdr\": %s,\n"
        "  \"UpdatedAt\": \"%s\"\n"
        "}\n",
        state.useCustomBrightness ? "true" : "false",
        state.hdrEnabled ? "true" : "false",
        EscapeJson(WideToUtf8(state.activePresetName)).c_str(),
        state.primaryBrightness,
        state.secondaryBrightness,
        state.blackDepth,
        state.antiBlue,
        state.contrast,
        state.vibrance,
        state.keepAwake ? "true" : "false",
        state.excludeFromCapture ? "true" : "false",
        state.useDdc ? "true" : "false",
        state.syncAutoHdr ? "true" : "false",
        EscapeJson(WideToUtf8(state.updatedAt)).c_str());
    WriteFileAtomicUtf8(appStatePath_, buf);
}

static void FillChannelCurve(
    uint16_t ramp[768], int offset, double gamma, double toeBoost, double toeSpan,
    double whitePoint, int zeroFloorIdx) {
    double relGamma = gamma / 2.20;
    for (int i = 0; i < 256; ++i) {
        double x = i / 255.0;
        double y = std::pow(x, relGamma);
        if (x > 0.0 && x < toeSpan) {
            double norm = x / toeSpan;
            double w = 1.0 - (norm * norm * (3.0 - 2.0 * norm));
            y *= (1.0 - toeBoost * w);
        }
        y *= whitePoint;
        int val = static_cast<int>(std::lround(std::max(0.0, std::min(1.0, y)) * 65535.0));
        if (i <= zeroFloorIdx) val = 0;
        else if (i == 255 && whitePoint >= 0.9999) val = 65535;
        else if (i > 0 && val < ramp[offset + i - 1]) val = ramp[offset + i - 1];
        ramp[offset + i] = static_cast<uint16_t>(val);
    }
}

void DisplayEngine::BuildOledDarkRamp(double gamma, double toeBoost, double toeSpan, double whitePoint, uint16_t outRamp[768]) {
    FillChannelCurve(outRamp, 0, gamma, toeBoost, toeSpan, whitePoint, 0);
    FillChannelCurve(outRamp, 256, gamma, toeBoost, toeSpan, whitePoint, 0);
    FillChannelCurve(outRamp, 512, gamma, toeBoost, toeSpan, whitePoint, 0);
}

void DisplayEngine::BuildOledAntiBlueRamp(int brightnessPct, int blackDepthPct, int antiBluePct, uint16_t outRamp[768]) {
    int bri = std::max(0, std::min(100, brightnessPct));
    int depth = std::max(0, std::min(35, blackDepthPct));
    int antiBlue = std::max(0, std::min(25, antiBluePct));

    double lutWp = 0.65 + 0.35 * (bri / 100.0);
    double baseGamma = 2.18 + (depth / 100.0) * 0.55;
    double toeRG = (depth / 100.0) * 0.65;
    double abNorm = antiBlue / 100.0;
    double span = 0.20;

    double toeG = toeRG * (1.0 + abNorm * 0.05);
    double wpG = lutWp * (1.0 - abNorm * 0.04);

    double gammaB = baseGamma + abNorm * 0.12;
    double toeB = std::min(0.32, toeRG * (1.0 + abNorm * 0.35) + abNorm * 0.08);
    double wpB = std::max(0.62, lutWp * (1.0 - abNorm * 0.22));
    int blueZeroFloor = (depth >= 14) ? 1 : 0;

    FillChannelCurve(outRamp, 0, baseGamma, toeRG, span, lutWp, 0);
    FillChannelCurve(outRamp, 256, baseGamma, toeG, span, wpG, 0);
    FillChannelCurve(outRamp, 512, gammaB, toeB, span, wpB, blueZeroFloor);
}

DWORD WINAPI DisplayEngine::WorkerProc(LPVOID param) {
    auto* self = static_cast<DisplayEngine*>(param);
    while (true) {
        bool full = false, hdr = false, ddc = true;
        int p = -1, s = -1, c = -1, v = -1, d = -1, b = -1;
        EnterCriticalSection(&self->workerCs_);
        full = self->nextFullSync_;
        hdr = self->nextHdr_;
        p = self->nextPri_;
        s = self->nextSec_;
        c = self->nextCon_;
        v = self->nextVib_;
        d = self->nextDepth_;
        b = self->nextBlue_;
        ddc = self->nextUseDdc_;
        self->nextFullSync_ = false;
        self->nextPri_ = self->nextSec_ = self->nextCon_ = self->nextVib_ = self->nextDepth_ = self->nextBlue_ = -1;
        LeaveCriticalSection(&self->workerCs_);

        if (full) {
            self->ApplyFullHardwareCore(hdr, p, s, c, v, d, b, ddc);
        } else {
            self->ApplyLutCore(hdr, p, s, d, b, false);
        }

        EnterCriticalSection(&self->workerCs_);
        if (!self->workerPending_) {
            self->workerRunning_ = false;
            LeaveCriticalSection(&self->workerCs_);
            break;
        }
        self->workerPending_ = false;
        LeaveCriticalSection(&self->workerCs_);
    }
    TrimProcessMemory();
    return 0;
}

void DisplayEngine::QueueLutPreviewAsync(bool hdrActive, int priBri, int secBri, int blackDepth, int antiBlue) {
    EnterCriticalSection(&workerCs_);
    nextHdr_ = hdrActive;
    if (priBri >= 0) nextPri_ = priBri;
    if (secBri >= 0) nextSec_ = secBri;
    if (blackDepth >= 0) nextDepth_ = blackDepth;
    if (antiBlue >= 0) nextBlue_ = antiBlue;
    if (workerRunning_) {
        workerPending_ = true;
        LeaveCriticalSection(&workerCs_);
        return;
    }
    workerRunning_ = true;
    workerPending_ = false;
    LeaveCriticalSection(&workerCs_);
    HANDLE h = CreateThread(nullptr, 65536, WorkerProc, this, 0, nullptr);
    if (h) CloseHandle(h);
}

void DisplayEngine::QueueHardwareSyncAsync(
    bool hdrActive, int priBri, int secBri, int contrast, int vibrance,
    int blackDepth, int antiBlue, bool useDdc) {
    EnterCriticalSection(&workerCs_);
    nextFullSync_ = true;
    nextHdr_ = hdrActive;
    nextUseDdc_ = useDdc;
    if (priBri >= 0) nextPri_ = priBri;
    if (secBri >= 0) nextSec_ = secBri;
    if (contrast >= 0) nextCon_ = contrast;
    if (vibrance >= 0) nextVib_ = vibrance;
    if (blackDepth >= 0) nextDepth_ = blackDepth;
    if (antiBlue >= 0) nextBlue_ = antiBlue;
    if (workerRunning_) {
        workerPending_ = true;
        LeaveCriticalSection(&workerCs_);
        return;
    }
    workerRunning_ = true;
    workerPending_ = false;
    LeaveCriticalSection(&workerCs_);
    HANDLE h = CreateThread(nullptr, 65536, WorkerProc, this, 0, nullptr);
    if (h) CloseHandle(h);
}

void DisplayEngine::SetPrimarySdrWhiteOnlyFast(int priBriPct, bool persistFinalValue) {
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) != ERROR_SUCCESS || paths == 0) return;
    std::vector<DISPLAYCONFIG_PATH_INFO> pathArr(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> modeArr(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, pathArr.data(), &modes, modeArr.data(), nullptr) != ERROR_SUCCESS) return;

    for (UINT32 i = 0; i < paths; ++i) {
        LM_DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 aci{};
        aci.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(15);
        aci.header.size = sizeof(aci);
        aci.header.adapterId = pathArr[i].targetInfo.adapterId;
        aci.header.id = pathArr[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&aci.header) == ERROR_SUCCESS && (aci.value & 0x10) != 0 && aci.activeColorMode == 2) {
            int clamped = std::max(0, std::min(100, priBriPct));
            LM_DISPLAYCONFIG_SET_SDR_WHITE_LEVEL setSdr{};
            setSdr.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(-18);
            setSdr.header.size = sizeof(setSdr);
            setSdr.header.adapterId = pathArr[i].targetInfo.adapterId;
            setSdr.header.id = pathArr[i].targetInfo.id;
            setSdr.sdrWhiteLevel = static_cast<UINT32>(1000 + clamped * 22);
            setSdr.finalValue = persistFinalValue ? 1 : 0;
            DisplayConfigSetDeviceInfo(&setSdr.header);
            break;
        }
    }
}

void DisplayEngine::ApplyLutCore(bool hdrActive, int priBri, int secBri, int blackDepth, int antiBlue, bool persistSdrWhite) {
    if (priBri >= 0) lastPriBri_ = priBri;
    if (secBri >= 0) lastSecBri_ = secBri;
    if (blackDepth >= 0) lastBlackDepth_ = blackDepth;
    if (antiBlue >= 0) lastAntiBlue_ = antiBlue;

    if (hdrActive && priBri >= 0) {
        SetPrimarySdrWhiteOnlyFast(priBri, persistSdrWhite);
    }

    auto displays = ProbeDisplays();
    bool updateAll = (blackDepth >= 0 || antiBlue >= 0);
    for (const auto& d : displays) {
        if (!updateAll && ((d.isPrimary && priBri < 0) || (!d.isPrimary && secBri < 0))) continue;
        int targetBri = d.isPrimary ? lastPriBri_ : lastSecBri_;
        uint16_t ramp[768] = {};
        BuildOledAntiBlueRamp(targetBri, lastBlackDepth_, lastAntiBlue_, ramp);
        HDC dc = CreateDCW(nullptr, d.deviceName.c_str(), nullptr, nullptr);
        if (dc) {
            ApplyGammaRampSafe(dc, ramp);
            DeleteDC(dc);
        }
    }
}

void DisplayEngine::ApplyNvApiVibrance(int targetPriVib) {
    HMODULE mod = LoadLibraryW(L"nvapi64.dll");
    if (!mod) return;
    auto qi = reinterpret_cast<NvQueryInterfaceFn>(GetProcAddress(mod, "nvapi_QueryInterface"));
    if (qi) {
        auto init = reinterpret_cast<NvInitFn>(qi(0x0150E828));
        auto enumD = reinterpret_cast<NvEnumDispFn>(qi(0x9ABDD40D));
        auto getN = reinterpret_cast<NvGetDispNameFn>(qi(0x22A78B05));
        auto getDvc = reinterpret_cast<NvDvcInfoFn>(qi(0x0E45002D));
        auto setDvc = reinterpret_cast<NvDvcInfoFn>(qi(0x4A82C2B1));
        if (init && enumD && getN && getDvc && setDvc && init() == 0) {
            auto displays = ProbeDisplays();
            std::string primaryAnsi = displays.empty() ? std::string() : WideToUtf8(displays[0].deviceName);
            uint32_t dbuf[8] = {};
            for (int i = 0; i < 4; ++i) {
                void* hd = nullptr;
                if (enumD(i, &hd) != 0) break;
                char nameBuf[64] = {};
                getN(hd, nameBuf);
                std::memset(dbuf, 0, sizeof(dbuf));
                dbuf[0] = (1u << 16) | 20u;
                if (getDvc(hd, 0, dbuf) == 0) {
                    int curDvc = static_cast<int>(dbuf[1]);
                    int minDvc = static_cast<int>(dbuf[2]);
                    int maxDvc = static_cast<int>(dbuf[3]);
                    int defDvc = static_cast<int>(dbuf[4]);
                    bool isPrim = !primaryAnsi.empty() && (_stricmp(nameBuf, primaryAnsi.c_str()) == 0);
                    int target = isPrim ? targetPriVib : defDvc;
                    if (curDvc != target && target >= minDvc && target <= maxDvc) {
                        dbuf[1] = static_cast<uint32_t>(target);
                        setDvc(hd, 0, dbuf);
                    }
                }
            }
        }
    }
    FreeLibrary(mod);
}

void DisplayEngine::ApplyFullHardwareCore(
    bool hdrActive, int priBri, int secBri, int contrast, int vibrance,
    int blackDepth, int antiBlue, bool useDdc) {
    ApplyLutCore(hdrActive, priBri, secBri, blackDepth, antiBlue, true);

    if (vibrance >= 0 && IsNvApiAvailable()) {
        ApplyNvApiVibrance(vibrance);
    }
    if (!useDdc) return;

    struct DdcArgs { bool hdr; int p; int s; int c; int b; };
    DdcArgs args{ hdrActive, priBri, secBri, contrast, antiBlue };
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hMon, HDC, LPRECT, LPARAM lp) -> BOOL {
        auto* a = reinterpret_cast<DdcArgs*>(lp);
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(hMon, &mi)) return TRUE;
        bool isPri = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
        bool needPri = isPri && !a->hdr && (a->p >= 0 || a->c >= 0 || a->b >= 0);
        bool needSec = !isPri && (a->s >= 0);
        if (!needPri && !needSec) return TRUE;

        DWORD count = 0;
        if (GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, &count) && count > 0) {
            std::vector<PHYSICAL_MONITOR> arr(count);
            if (GetPhysicalMonitorsFromHMONITOR(hMon, count, arr.data())) {
                HANDLE pm = arr[0].hPhysicalMonitor;
                if (isPri) {
                    if (a->p >= 0 && a->p <= 100) SetMonitorBrightness(pm, static_cast<DWORD>(a->p));
                    if (a->c >= 0 && a->c <= 100) SetVCPFeature(pm, kVcpContrast, static_cast<DWORD>(a->c));
                    if (a->b >= 0 && a->b <= 25) {
                        DWORD blueGain = (a->b >= 15) ? 44u : 46u;
                        SetVCPFeature(pm, kVcpRedGain, 50u);
                        SetVCPFeature(pm, kVcpGreenGain, 49u);
                        SetVCPFeature(pm, kVcpBlueGain, blueGain);
                    }
                } else {
                    if (a->s >= 0 && a->s <= 100) SetMonitorBrightness(pm, static_cast<DWORD>(a->s));
                }
                DestroyPhysicalMonitors(count, arr.data());
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&args));
}

void DisplayEngine::SyncAutoHdrPreference(bool enableHdr) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\DirectX\\UserGpuPreferences", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        const wchar_t* val = enableHdr
            ? L"VRROptimizeEnable=1;AutoHDREnable=1;SwapEffectUpgradeEnable=1;OptimizationsForWindowedGames=1;"
            : L"VRROptimizeEnable=1;AutoHDREnable=0;SwapEffectUpgradeEnable=1;OptimizationsForWindowedGames=1;";
        RegSetValueExW(hKey, L"DirectXUserGlobalSettings", 0, REG_SZ,
            reinterpret_cast<const BYTE*>(val), static_cast<DWORD>((wcslen(val) + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }
}

bool DisplayEngine::SetHdrAndLevelsSync(
    bool enableHdr, int priBri, int secBri, int contrast, int vibrance,
    int blackDepth, int antiBlue, bool useDdc, bool syncAutoHdr) {
    bool changed = false;
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) == ERROR_SUCCESS && paths > 0) {
        std::vector<DISPLAYCONFIG_PATH_INFO> pathArr(paths);
        std::vector<DISPLAYCONFIG_MODE_INFO> modeArr(modes);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, pathArr.data(), &modes, modeArr.data(), nullptr) == ERROR_SUCCESS) {
            for (UINT32 i = 0; i < paths; ++i) {
                LM_DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 aci{};
                aci.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(15);
                aci.header.size = sizeof(aci);
                aci.header.adapterId = pathArr[i].targetInfo.adapterId;
                aci.header.id = pathArr[i].targetInfo.id;
                if (DisplayConfigGetDeviceInfo(&aci.header) != ERROR_SUCCESS) continue;

                bool hdrSup = (aci.value & 0x10) != 0;
                bool hdrUser = (aci.value & 0x20) != 0;
                bool wcgSup = (aci.value & 0x40) != 0;
                bool wcgUser = (aci.value & 0x80) != 0;
                bool wcgOn = (aci.activeColorMode == 1) || (wcgSup && wcgUser);

                if (enableHdr) {
                    if (!hdrSup) continue;
                    changed = true;
                    if (aci.activeColorMode != 2 || !hdrUser) {
                        LM_DISPLAYCONFIG_SET_HDR_STATE setHdr{};
                        setHdr.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(16);
                        setHdr.header.size = sizeof(setHdr);
                        setHdr.header.adapterId = pathArr[i].targetInfo.adapterId;
                        setHdr.header.id = pathArr[i].targetInfo.id;
                        setHdr.enableHdr = 1;
                        DisplayConfigSetDeviceInfo(&setHdr.header);
                        Sleep(550);
                    }
                    SetPrimarySdrWhiteOnlyFast(priBri, true);
                } else {
                    if (hdrSup && (hdrUser || aci.activeColorMode == 2)) {
                        LM_DISPLAYCONFIG_SET_HDR_STATE setHdr{};
                        setHdr.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(16);
                        setHdr.header.size = sizeof(setHdr);
                        setHdr.header.adapterId = pathArr[i].targetInfo.adapterId;
                        setHdr.header.id = pathArr[i].targetInfo.id;
                        setHdr.enableHdr = 0;
                        DisplayConfigSetDeviceInfo(&setHdr.header);
                        Sleep(550);
                        DisplayConfigGetDeviceInfo(&aci.header);
                        wcgSup = (aci.value & 0x40) != 0;
                        wcgUser = (aci.value & 0x80) != 0;
                        wcgOn = (aci.activeColorMode == 1) || (wcgSup && wcgUser);
                        changed = true;
                    }
                    if (wcgOn) {
                        LM_DISPLAYCONFIG_SET_WCG_STATE setWcg{};
                        setWcg.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(17);
                        setWcg.header.size = sizeof(setWcg);
                        setWcg.header.adapterId = pathArr[i].targetInfo.adapterId;
                        setWcg.header.id = pathArr[i].targetInfo.id;
                        setWcg.enableWcg = 0;
                        DisplayConfigSetDeviceInfo(&setWcg.header);
                        Sleep(350);
                        changed = true;
                    }
                }
            }
        }
    }
    if (syncAutoHdr) SyncAutoHdrPreference(enableHdr);
    ApplyFullHardwareCore(enableHdr, priBri, secBri, contrast, vibrance, blackDepth, antiBlue, useDdc);
    return changed;
}

bool DisplayEngine::LoadBlackoutStateFile(SavedBrightnessState& outState) {
    outState = SavedBrightnessState{};
    std::string raw;
    if (!ReadFileUtf8(blackoutStatePath_, raw)) return false;

    size_t n = raw.size();
    JsonGetBool(raw, "Active", 0, n, outState.active);
    std::string savedAt;
    if (JsonGetString(raw, "SavedAtUtc", 0, n, savedAt)) outState.savedAtUtc = Utf8ToWide(savedAt);

    size_t arrPos = raw.find("\"Monitors\"");
    if (arrPos != std::string::npos) {
        size_t cur = raw.find('{', arrPos);
        while (cur != std::string::npos && cur < n) {
            size_t objEnd = raw.find('}', cur);
            if (objEnd == std::string::npos) break;
            SavedMonitorEntry e;
            std::string tmp;
            int iv = 0;
            if (JsonGetString(raw, "Key", cur, objEnd, tmp)) e.key = Utf8ToWide(tmp);
            if (JsonGetString(raw, "DeviceName", cur, objEnd, tmp)) e.deviceName = Utf8ToWide(tmp);
            if (JsonGetString(raw, "Description", cur, objEnd, tmp)) e.description = Utf8ToWide(tmp);
            if (JsonGetInt(raw, "PhysicalIndex", cur, objEnd, iv)) e.physicalIndex = iv;
            if (JsonGetInt(raw, "MinBrightness", cur, objEnd, iv)) e.minBrightness = static_cast<DWORD>(iv);
            if (JsonGetInt(raw, "OriginalBrightness", cur, objEnd, iv)) e.originalBrightness = static_cast<DWORD>(iv);
            if (JsonGetInt(raw, "MaxBrightness", cur, objEnd, iv)) e.maxBrightness = static_cast<DWORD>(iv);
            if (!e.key.empty()) outState.monitors.push_back(e);
            cur = raw.find('{', objEnd + 1);
        }
    }
    return true;
}

bool DisplayEngine::HasPendingBlackoutRecovery() {
    SavedBrightnessState st;
    return LoadBlackoutStateFile(st) && st.active && !st.monitors.empty();
}

int DisplayEngine::DimAllMonitorsForBlackout(bool dryRun) {
    EnterCriticalSection(&blackoutCs_);
    SavedBrightnessState existing;
    bool hasExisting = LoadBlackoutStateFile(existing) && existing.active && !existing.monitors.empty();
    if (!hasExisting) {
        existing = SavedBrightnessState{};
        existing.active = true;
        existing.savedAtUtc = GetUtcIsoNow();
        auto displays = ProbeDisplays();
        for (const auto& d : displays) {
            if (!d.ddcSupported) continue;
            SavedMonitorEntry e;
            e.key = d.ddcKey;
            e.deviceName = d.deviceName;
            e.physicalIndex = 0;
            e.description = d.physicalDescription;
            e.minBrightness = d.minBrightness;
            e.originalBrightness = d.currentBrightness;
            e.maxBrightness = d.maxBrightness;
            existing.monitors.push_back(e);
        }

        std::string json = "{\"Active\":true,\"SavedAtUtc\":\"" + EscapeJson(WideToUtf8(existing.savedAtUtc)) + "\",\"Monitors\":[";
        for (size_t i = 0; i < existing.monitors.size(); ++i) {
            const auto& m = existing.monitors[i];
            if (i > 0) json += ",";
            char item[512] = {};
            _snprintf_s(item, _TRUNCATE,
                "{\"Key\":\"%s\",\"DeviceName\":\"%s\",\"PhysicalIndex\":%d,\"Description\":\"%s\",\"MinBrightness\":%lu,\"OriginalBrightness\":%lu,\"MaxBrightness\":%lu}",
                EscapeJson(WideToUtf8(m.key)).c_str(),
                EscapeJson(WideToUtf8(m.deviceName)).c_str(),
                m.physicalIndex,
                EscapeJson(WideToUtf8(m.description)).c_str(),
                m.minBrightness, m.originalBrightness, m.maxBrightness);
            json += item;
        }
        json += "]}";
        WriteFileAtomicUtf8(blackoutStatePath_, json);
    }

    int count = static_cast<int>(existing.monitors.size());
    int result = count;
    if (!dryRun && count > 0) {
        std::vector<std::pair<std::wstring, DWORD>> targets;
        for (const auto& m : existing.monitors) targets.emplace_back(m.key, m.minBrightness);
        result = ApplyDdcBrightnessTargets(targets);
    }
    LeaveCriticalSection(&blackoutCs_);
    return result;
}

int DisplayEngine::RestoreBlackoutMonitors(bool dryRun) {
    EnterCriticalSection(&blackoutCs_);
    SavedBrightnessState st;
    if (!LoadBlackoutStateFile(st) || st.monitors.empty()) {
        DeleteFileW(blackoutStatePath_.c_str());
        LeaveCriticalSection(&blackoutCs_);
        return 0;
    }

    int restored = 0;
    if (dryRun) {
        restored = static_cast<int>(st.monitors.size());
    } else {
        int woken = WakeAllMonitors();
        if (woken > 0) Sleep(250);
        std::vector<std::pair<std::wstring, DWORD>> targets;
        for (const auto& m : st.monitors) {
            DWORD val = m.originalBrightness;
            if (val < m.minBrightness) val = m.minBrightness;
            if (m.maxBrightness > m.minBrightness && val > m.maxBrightness) val = m.maxBrightness;
            targets.emplace_back(m.key, val);
        }
        restored = ApplyDdcBrightnessTargets(targets);
    }

    DeleteFileW(blackoutStatePath_.c_str());
    LeaveCriticalSection(&blackoutCs_);
    return restored;
}

int DisplayEngine::WakeAllMonitors() {
    int woken = SetMonitorsDpmPowerMode(kPowerOn);
    SendNotifyMessageW(HWND_BROADCAST, WM_SYSCOMMAND, SC_MONITORPOWER, kMonitorOn);
    return woken;
}

int DisplayEngine::SetMonitorsDpmPowerMode(DWORD mode) {
    struct Ctx { DWORD mode; int updated; };
    Ctx ctx{ mode, 0 };
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hMon, HDC, LPRECT, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        DWORD count = 0;
        if (GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, &count) && count > 0) {
            std::vector<PHYSICAL_MONITOR> arr(count);
            if (GetPhysicalMonitorsFromHMONITOR(hMon, count, arr.data())) {
                for (DWORD i = 0; i < count; ++i) {
                    for (int attempt = 0; attempt < 3; ++attempt) {
                        if (SetVCPFeature(arr[i].hPhysicalMonitor, kVcpPowerMode, c->mode)) {
                            c->updated++;
                            break;
                        }
                        Sleep(50);
                    }
                }
                DestroyPhysicalMonitors(count, arr.data());
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return ctx.updated;
}

int DisplayEngine::ApplyDdcBrightnessTargets(const std::vector<std::pair<std::wstring, DWORD>>& targets) {
    struct Ctx { const std::vector<std::pair<std::wstring, DWORD>>* targets; int applied; };
    Ctx ctx{ &targets, 0 };
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hMon, HDC, LPRECT, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(hMon, &mi)) return TRUE;
        DWORD count = 0;
        if (GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, &count) && count > 0) {
            std::vector<PHYSICAL_MONITOR> arr(count);
            if (GetPhysicalMonitorsFromHMONITOR(hMon, count, arr.data())) {
                for (DWORD i = 0; i < count; ++i) {
                    wchar_t key[64] = {};
                    _snwprintf_s(key, _TRUNCATE, L"%s#%lu", mi.szDevice, i);
                    for (const auto& t : *c->targets) {
                        if (_wcsicmp(t.first.c_str(), key) == 0) {
                            for (int attempt = 0; attempt < 3; ++attempt) {
                                if (SetMonitorBrightness(arr[i].hPhysicalMonitor, t.second)) {
                                    c->applied++;
                                    break;
                                }
                                Sleep(50);
                            }
                            break;
                        }
                    }
                }
                DestroyPhysicalMonitors(count, arr.data());
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return ctx.applied;
}

} // namespace LumaMode
