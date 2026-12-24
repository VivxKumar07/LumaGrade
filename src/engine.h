#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>
#include <vector>

struct GradeParams {
    float brightness   = 1.09f; // 0.70 .. 1.35
    float gamma        = 0.90f; // 0.55 .. 1.40
    float shadowLift   = 0.00f; // 0.00 .. 0.18 (default 0 prevents whitish haze)
    float contrast     = 0.18f; // -0.20 .. 0.50
    float warmth       = 0.02f; // -0.30 .. 0.30
    float autoStrength = 0.65f; // 0.00 .. 1.00
};

struct AppConfig {
    bool enabled         = true;
    bool autoEnabled     = true;
    bool minimizeToTray  = true;
    bool launchOnStartup = false;
    int  presetIndex     = 0;   // 0=Auto, 1=Cinema, 2=Vivid, 3=Night, 4=Natural, 5=Custom
    std::wstring monitor = L"ALL";
    GradeParams params;
};

struct MonitorInfo {
    std::wstring deviceName;
    std::wstring label;
    RECT bounds{};
    bool isPrimary = false;
};

struct SceneStats {
    float avgLuma        = 0.45f;
    float shadowRatio    = 0.25f;
    float highlightRatio = 0.15f;
    float avgR = 0.45f, avgG = 0.45f, avgB = 0.45f;
    bool  isProtected    = false;
    std::wstring label   = L"Balanced";
};

const wchar_t* GetPresetName(int index);
GradeParams GetPresetParams(int index);

std::wstring GetConfigPath();
void LoadConfig(AppConfig& cfg);
void SaveConfig(const AppConfig& cfg);
bool IsStartupEnabled();
bool SetStartupEnabled(bool enable);

class DisplayEngine {
public:
    DisplayEngine();
    ~DisplayEngine();

    void RefreshMonitors();
    const std::vector<MonitorInfo>& Monitors() const { return m_monitors; }

    bool Apply(const GradeParams& params, const std::wstring& targetMonitor,
               float biasR = 1.0f, float biasG = 1.0f, float biasB = 1.0f);
    void RestoreAll(bool forceIdentity = true);

    static void ComputeCurves(const GradeParams& p,
                              float biasR, float biasG, float biasB,
                              float outR[256], float outG[256], float outB[256]);

private:
    std::vector<MonitorInfo> m_monitors;
    static void MakeIdentity(WORD ramp[3][256]);
    static bool SetRampForDevice(const std::wstring& dev, const WORD ramp[3][256]);
};

class SceneAnalyzer {
public:
    SceneAnalyzer();
    SceneStats Sample(const MonitorInfo* mon);
    GradeParams ComputeEffective(const GradeParams& base, bool autoEnabled,
                                 const SceneStats& stats,
                                 float& outBiasR, float& outBiasG, float& outBiasB);
    void ResetSmoothing();
    const SceneStats& LastStats() const { return m_last; }

private:
    static constexpr int kW = 48;
    static constexpr int kH = 27;
    std::vector<BYTE> m_pixels;
    SceneStats m_last;
    float m_dGamma    = 0.0f;
    float m_dShadow   = 0.0f;
    float m_dBright   = 0.0f;
    float m_dContrast = 0.0f;
    float m_biasR = 1.0f, m_biasG = 1.0f, m_biasB = 1.0f;
};
