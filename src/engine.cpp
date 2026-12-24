#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

static inline float ClampF(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float ApplySCurve(float x, float contrast) {
    if (std::fabs(contrast) < 0.0001f) return x;
    float s = x * x * (3.0f - 2.0f * x);
    return ClampF(x + contrast * (s - x), 0.0f, 1.0f);
}

const wchar_t* GetPresetName(int index) {
    switch (index) {
        case 0: return L"Auto";
        case 1: return L"Cinema";
        case 2: return L"Vivid";
        case 3: return L"Night";
        case 4: return L"Natural";
        default: return L"Custom";
    }
}

GradeParams GetPresetParams(int index) {
    GradeParams p;
    switch (index) {
        case 0: // Auto (bright, crisp, black-anchored)
            p = { 1.09f, 0.90f, 0.00f, 0.18f, 0.02f, 0.65f };
            break;
        case 1: // Cinema
            p = { 1.12f, 0.86f, 0.01f, 0.22f, 0.04f, 0.55f };
            break;
        case 2: // Vivid
            p = { 1.11f, 0.88f, 0.00f, 0.32f, -0.02f, 0.45f };
            break;
        case 3: // Night Boost
            p = { 1.18f, 0.78f, 0.03f, 0.24f, 0.06f, 0.75f };
            break;
        case 4: // Natural (neutral)
        default:
            p = { 1.00f, 1.00f, 0.00f, 0.00f, 0.00f, 0.00f };
            break;
    }
    return p;
}

std::wstring GetConfigPath() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring path(exe);
    size_t pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos) path = path.substr(0, pos + 1);
    return path + L"LumaGrade.ini";
}

static float ReadIniFloat(const wchar_t* key, float def, const std::wstring& path) {
    wchar_t buf[64]{};
    wchar_t defBuf[64]{};
    swprintf_s(defBuf, L"%.4f", def);
    GetPrivateProfileStringW(L"LumaGrade", key, defBuf, buf, 64, path.c_str());
    return static_cast<float>(_wtof(buf));
}

static void WriteIniFloat(const wchar_t* key, float val, const std::wstring& path) {
    wchar_t buf[64]{};
    swprintf_s(buf, L"%.4f", val);
    WritePrivateProfileStringW(L"LumaGrade", key, buf, path.c_str());
}

void LoadConfig(AppConfig& cfg) {
    std::wstring path = GetConfigPath();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        cfg.enabled = true;
        cfg.autoEnabled = true;
        cfg.minimizeToTray = true;
        cfg.presetIndex = 0;
        cfg.monitor = L"ALL";
        cfg.params = GetPresetParams(0);
        return;
    }
    cfg.enabled        = GetPrivateProfileIntW(L"LumaGrade", L"Enabled", 1, path.c_str()) != 0;
    cfg.autoEnabled    = GetPrivateProfileIntW(L"LumaGrade", L"AutoEnabled", 1, path.c_str()) != 0;
    cfg.minimizeToTray = GetPrivateProfileIntW(L"LumaGrade", L"MinimizeToTray", 1, path.c_str()) != 0;
    cfg.launchOnStartup = IsStartupEnabled();
    cfg.presetIndex    = GetPrivateProfileIntW(L"LumaGrade", L"PresetIndex", 0, path.c_str());

    wchar_t monBuf[128]{};
    GetPrivateProfileStringW(L"LumaGrade", L"Monitor", L"ALL", monBuf, 128, path.c_str());
    cfg.monitor = monBuf;

    cfg.params.brightness   = ClampF(ReadIniFloat(L"Brightness", 1.09f, path), 0.70f, 1.35f);
    cfg.params.gamma        = ClampF(ReadIniFloat(L"Gamma", 0.90f, path), 0.55f, 1.40f);
    cfg.params.shadowLift   = ClampF(ReadIniFloat(L"ShadowLift", 0.00f, path), 0.00f, 0.18f);
    cfg.params.contrast     = ClampF(ReadIniFloat(L"Contrast", 0.18f, path), -0.20f, 0.50f);
    cfg.params.warmth       = ClampF(ReadIniFloat(L"Warmth", 0.02f, path), -0.30f, 0.30f);
    cfg.params.autoStrength = ClampF(ReadIniFloat(L"AutoStrength", 0.65f, path), 0.00f, 1.00f);
}

void SaveConfig(const AppConfig& cfg) {
    std::wstring path = GetConfigPath();
    WritePrivateProfileStringW(L"LumaGrade", L"Enabled", cfg.enabled ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"LumaGrade", L"AutoEnabled", cfg.autoEnabled ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"LumaGrade", L"MinimizeToTray", cfg.minimizeToTray ? L"1" : L"0", path.c_str());
    wchar_t pBuf[16]{};
    swprintf_s(pBuf, L"%d", cfg.presetIndex);
    WritePrivateProfileStringW(L"LumaGrade", L"PresetIndex", pBuf, path.c_str());
    WritePrivateProfileStringW(L"LumaGrade", L"Monitor", cfg.monitor.c_str(), path.c_str());

    WriteIniFloat(L"Brightness", cfg.params.brightness, path);
    WriteIniFloat(L"Gamma", cfg.params.gamma, path);
    WriteIniFloat(L"ShadowLift", cfg.params.shadowLift, path);
    WriteIniFloat(L"Contrast", cfg.params.contrast, path);
    WriteIniFloat(L"Warmth", cfg.params.warmth, path);
    WriteIniFloat(L"AutoStrength", cfg.params.autoStrength, path);
}

// ── DisplayEngine ──────────────────────────────────────────────────────────

bool IsStartupEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    LONG res = RegQueryValueExW(hKey, L"LumaGrade", nullptr, &type, nullptr, &size);
    RegCloseKey(hKey);
    return (res == ERROR_SUCCESS && size > 0);
}

bool SetStartupEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    LONG res = ERROR_SUCCESS;
    if (enable) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = std::wstring(L"\"") + exe + L"\" --tray";
        DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
        res = RegSetValueExW(hKey, L"LumaGrade", 0, REG_SZ,
                             reinterpret_cast<const BYTE*>(cmd.c_str()), bytes);
    } else {
        res = RegDeleteValueW(hKey, L"LumaGrade");
        if (res == ERROR_FILE_NOT_FOUND) res = ERROR_SUCCESS;
    }
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

static BOOL CALLBACK MonitorEnumProc(HMONITOR hMon, HDC, LPRECT, LPARAM lp) {
    auto* list = reinterpret_cast<std::vector<MonitorInfo>*>(lp);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        MonitorInfo info;
        info.deviceName = mi.szDevice;
        info.bounds = mi.rcMonitor;
        info.isPrimary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
        std::wstring shortName = info.deviceName;
        if (shortName.rfind(L"\\\\.\\", 0) == 0) shortName = shortName.substr(4);
        int w = mi.rcMonitor.right - mi.rcMonitor.left;
        int h = mi.rcMonitor.bottom - mi.rcMonitor.top;
        wchar_t buf[128]{};
        swprintf_s(buf, L"%s \u2014 %d\u00D7%d%s", shortName.c_str(), w, h, info.isPrimary ? L" (Primary)" : L"");
        info.label = buf;
        list->push_back(info);
    }
    return TRUE;
}

DisplayEngine::DisplayEngine() {
    RefreshMonitors();
}

DisplayEngine::~DisplayEngine() {
    RestoreAll(true);
}

void DisplayEngine::RefreshMonitors() {
    m_monitors.clear();
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&m_monitors));
}

void DisplayEngine::MakeIdentity(WORD ramp[3][256]) {
    for (int i = 0; i < 256; ++i) {
        WORD v = static_cast<WORD>(i * 257);
        ramp[0][i] = v;
        ramp[1][i] = v;
        ramp[2][i] = v;
    }
}

bool DisplayEngine::SetRampForDevice(const std::wstring& dev, const WORD ramp[3][256]) {
    HDC hdc = CreateDCW(dev.c_str(), nullptr, nullptr, nullptr);
    if (!hdc) return false;
    BOOL ok = SetDeviceGammaRamp(hdc, const_cast<WORD(*)[256]>(ramp));
    DeleteDC(hdc);
    return ok != FALSE;
}

void DisplayEngine::ComputeCurves(const GradeParams& p,
                                  float biasR, float biasG, float biasB,
                                  float outR[256], float outG[256], float outB[256]) {
    float gamma      = ClampF(p.gamma, 0.50f, 1.50f);
    float brightness = ClampF(p.brightness, 0.65f, 1.40f);
    float shadowLift = ClampF(p.shadowLift, 0.00f, 0.20f);
    float contrast   = ClampF(p.contrast, -0.25f, 0.55f);
    float warmth     = ClampF(p.warmth, -0.35f, 0.35f);

    float rGain = (1.0f + warmth * 0.24f) * biasR;
    float gGain = (1.0f + warmth * 0.03f) * biasG;
    float bGain = (1.0f - warmth * 0.26f) * biasB;

    for (int i = 0; i < 256; ++i) {
        if (i == 0) {
            // Anchor true black at 0 to prevent milky/whitish haze
            outR[0] = outG[0] = outB[0] = 0.0f;
            continue;
        }
        float x = static_cast<float>(i) / 255.0f;

        // Smooth mid-shadow recovery that vanishes at pure black and pure white
        float lift = shadowLift * std::pow(x, 0.65f) * std::pow(1.0f - x, 2.2f) * 2.4f;
        float y = ClampF(x + lift, 0.0f, 1.0f);

        // Gamma curve (<1 brightens midtones naturally)
        y = std::pow(y, gamma);

        // Highlight-safe brightness boost (bell rolloff stops whiteout clipping)
        float boost = brightness - 1.0f;
        if (boost > 0.0f) {
            y = ClampF(y + boost * 0.45f * y * (1.0f - y * 0.52f), 0.0f, 1.0f);
        } else if (boost < 0.0f) {
            y = ClampF(y * brightness, 0.0f, 1.0f);
        }

        // Crisp S-curve contrast keeps blacks deep and colors rich
        y = ApplySCurve(y, contrast);

        outR[i] = ClampF(y * rGain, 0.0f, 1.0f);
        outG[i] = ClampF(y * gGain, 0.0f, 1.0f);
        outB[i] = ClampF(y * bGain, 0.0f, 1.0f);
    }
}

bool DisplayEngine::Apply(const GradeParams& params, const std::wstring& targetMonitor,
                          float biasR, float biasG, float biasB) {
    float rC[256], gC[256], bC[256];
    ComputeCurves(params, biasR, biasG, biasB, rC, gC, bC);

    WORD ramp[3][256];
    for (int i = 0; i < 256; ++i) {
        ramp[0][i] = static_cast<WORD>(ClampF(rC[i], 0.0f, 1.0f) * 65535.0f + 0.5f);
        ramp[1][i] = static_cast<WORD>(ClampF(gC[i], 0.0f, 1.0f) * 65535.0f + 0.5f);
        ramp[2][i] = static_cast<WORD>(ClampF(bC[i], 0.0f, 1.0f) * 65535.0f + 0.5f);
    }

    bool anyOk = false;
    for (const auto& mon : m_monitors) {
        if (targetMonitor != L"ALL" && mon.deviceName != targetMonitor) continue;
        if (SetRampForDevice(mon.deviceName, ramp)) {
            anyOk = true;
        } else {
            // Soften blend if Windows driver rejects an aggressive ramp
            const float blends[] = { 0.85f, 0.70f, 0.55f, 0.40f };
            for (float b : blends) {
                WORD safe[3][256];
                for (int i = 0; i < 256; ++i) {
                    float lin = static_cast<float>(i) / 255.0f;
                    safe[0][i] = static_cast<WORD>(ClampF(lin + (rC[i] - lin) * b, 0.0f, 1.0f) * 65535.0f + 0.5f);
                    safe[1][i] = static_cast<WORD>(ClampF(lin + (gC[i] - lin) * b, 0.0f, 1.0f) * 65535.0f + 0.5f);
                    safe[2][i] = static_cast<WORD>(ClampF(lin + (bC[i] - lin) * b, 0.0f, 1.0f) * 65535.0f + 0.5f);
                }
                if (SetRampForDevice(mon.deviceName, safe)) {
                    anyOk = true;
                    break;
                }
            }
        }
    }
    return anyOk;
}

void DisplayEngine::RestoreAll(bool) {
    WORD id[3][256];
    MakeIdentity(id);
    for (const auto& mon : m_monitors) {
        SetRampForDevice(mon.deviceName, id);
    }
}

// ── SceneAnalyzer ──────────────────────────────────────────────────────────

SceneAnalyzer::SceneAnalyzer() {
    m_pixels.resize(kW * kH * 4);
}

void SceneAnalyzer::ResetSmoothing() {
    m_dGamma = m_dShadow = m_dBright = m_dContrast = 0.0f;
    m_biasR = m_biasG = m_biasB = 1.0f;
}

SceneStats SceneAnalyzer::Sample(const MonitorInfo* mon) {
    HDC hdcScreen = GetDC(nullptr);
    if (!hdcScreen) return m_last;

    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hdcScreen, kW, kH);
    HGDIOBJ old = SelectObject(hdcMem, hBmp);
    SetStretchBltMode(hdcMem, HALFTONE);

    int sx = mon ? mon->bounds.left : 0;
    int sy = mon ? mon->bounds.top : 0;
    int sw = mon ? (mon->bounds.right - mon->bounds.left) : GetSystemMetrics(SM_CXSCREEN);
    int sh = mon ? (mon->bounds.bottom - mon->bounds.top) : GetSystemMetrics(SM_CYSCREEN);

    if (StretchBlt(hdcMem, 0, 0, kW, kH, hdcScreen, sx, sy, sw, sh, SRCCOPY)) {
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = kW;
        bmi.bmiHeader.biHeight = -kH;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        if (GetDIBits(hdcMem, hBmp, 0, kH, m_pixels.data(), &bmi, DIB_RGB_COLORS)) {
            int total = kW * kH;
            float sumR = 0, sumG = 0, sumB = 0, sumL = 0, maxL = 0;
            int shadows = 0, highs = 0;

            for (int i = 0; i < total * 4; i += 4) {
                float b = m_pixels[i] / 255.0f;
                float g = m_pixels[i + 1] / 255.0f;
                float r = m_pixels[i + 2] / 255.0f;
                float l = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                sumR += r; sumG += g; sumB += b; sumL += l;
                if (l > maxL) maxL = l;
                if (l < 0.25f) ++shadows;
                else if (l > 0.80f) ++highs;
            }

            SceneStats s;
            s.avgR = sumR / total;
            s.avgG = sumG / total;
            s.avgB = sumB / total;
            s.avgLuma = sumL / total;
            s.shadowRatio = static_cast<float>(shadows) / total;
            s.highlightRatio = static_cast<float>(highs) / total;
            s.isProtected = (maxL < 0.015f && s.avgLuma < 0.005f);

            if (s.isProtected) s.label = L"Hold (Black)";
            else if (s.avgLuma < 0.19f) s.label = L"Very dark scene";
            else if (s.avgLuma < 0.34f) s.label = L"Dim scene";
            else if (s.avgLuma < 0.58f) s.label = L"Balanced scene";
            else if (s.avgLuma < 0.78f) s.label = L"Bright scene";
            else s.label = L"Very bright";

            m_last = s;
        }
    }

    SelectObject(hdcMem, old);
    DeleteObject(hBmp);
    DeleteDC(hdcMem);
    ReleaseDC(nullptr, hdcScreen);
    return m_last;
}

GradeParams SceneAnalyzer::ComputeEffective(const GradeParams& base, bool autoEnabled,
                                            const SceneStats& s,
                                            float& outBiasR, float& outBiasG, float& outBiasB) {
    if (!autoEnabled || base.autoStrength <= 0.001f) {
        m_dGamma *= 0.8f; m_dShadow *= 0.8f; m_dBright *= 0.8f; m_dContrast *= 0.8f;
        m_biasR = 1.0f + (m_biasR - 1.0f) * 0.8f;
        m_biasG = 1.0f + (m_biasG - 1.0f) * 0.8f;
        m_biasB = 1.0f + (m_biasB - 1.0f) * 0.8f;
        outBiasR = outBiasG = outBiasB = 1.0f;
        return base;
    }

    float st = ClampF(base.autoStrength, 0.0f, 1.0f);
    float tG = m_dGamma, tS = m_dShadow, tB = m_dBright, tC = m_dContrast;
    float tbR = m_biasR, tbG = m_biasG, tbB = m_biasB;

    if (!s.isProtected) {
        float darkness = ClampF((0.44f - s.avgLuma) / 0.38f, -1.0f, 1.0f);
        float shPress  = ClampF((s.shadowRatio - 0.35f) / 0.55f, 0.0f, 1.0f);
        float hiPress  = ClampF((s.highlightRatio - 0.35f) / 0.50f, 0.0f, 1.0f);

        if (darkness >= 0.0f) {
            tG = (-0.14f * darkness - 0.04f * shPress) * st;
            tS = 0.014f * shPress * st;
            tB = 0.08f * darkness * st;
            tC = (0.06f * darkness + 0.07f * shPress) * st;
        } else {
            float pull = -darkness;
            tG = (0.12f * pull + 0.04f * hiPress) * st;
            tS = -0.01f * pull * st;
            tB = -0.09f * pull * st;
            tC = 0.03f * pull * st;
        }

        float mean = (s.avgR + s.avgG + s.avgB) / 3.0f;
        if (mean > 0.08f && s.avgLuma >= 0.06f) {
            float wb = 0.08f * st;
            tbR = ClampF(1.0f + ((mean - s.avgR) / mean) * wb, 0.96f, 1.04f);
            tbG = ClampF(1.0f + ((mean - s.avgG) / mean) * wb, 0.97f, 1.03f);
            tbB = ClampF(1.0f + ((mean - s.avgB) / mean) * wb, 0.96f, 1.04f);
        } else {
            tbR = tbG = tbB = 1.0f;
        }
    }

    const float a = 0.20f;
    m_dGamma    += (tG - m_dGamma) * a;
    m_dShadow   += (tS - m_dShadow) * a;
    m_dBright   += (tB - m_dBright) * a;
    m_dContrast += (tC - m_dContrast) * a;
    m_biasR     += (tbR - m_biasR) * a;
    m_biasG     += (tbG - m_biasG) * a;
    m_biasB     += (tbB - m_biasB) * a;

    GradeParams eff = base;
    eff.brightness = ClampF(base.brightness + m_dBright, 0.70f, 1.35f);
    eff.gamma      = ClampF(base.gamma + m_dGamma, 0.55f, 1.35f);
    eff.shadowLift = ClampF(base.shadowLift + m_dShadow, 0.00f, 0.18f);
    eff.contrast   = ClampF(base.contrast + m_dContrast, -0.20f, 0.50f);
    outBiasR = m_biasR; outBiasG = m_biasG; outBiasB = m_biasB;
    return eff;
}
