#include "engine.h"
#include "resource.h"

#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")

using namespace Gdiplus;

static const wchar_t* kWndClass = L"LumaGradeMainWnd";
static constexpr UINT WM_TRAYICON = WM_APP + 10;
static constexpr UINT_PTR TIMER_SCENE = 1;
static constexpr int HK_TOGGLE = 1;
static constexpr int HK_UP     = 2;
static constexpr int HK_DOWN   = 3;
static constexpr int HK_RESET  = 4;

// Logical client dimensions (compact & balanced, NOT widened)
static constexpr int kBaseW = 452;
static constexpr int kBaseH = 542;

enum HitId {
    HIT_NONE = 0,
    HIT_AUTO_OPT,
    HIT_POWER,
    HIT_DISPLAY_DD,
    HIT_RESET_BTN,
    HIT_PAUSE_BTN,
    HIT_PRESET_DD,
    HIT_TOGGLE_AUTO,
    HIT_TOGGLE_TRAY,
    HIT_TOGGLE_STARTUP,
    HIT_SLIDER_BRIGHT = 100,
    HIT_SLIDER_GAMMA,
    HIT_SLIDER_SHADOW,
    HIT_SLIDER_CONTRAST,
    HIT_SLIDER_WARMTH,
    HIT_SLIDER_AUTOSTR,
    HIT_PILL_BRIGHT = 200,
    HIT_PILL_GAMMA,
    HIT_PILL_SHADOW,
    HIT_PILL_CONTRAST,
    HIT_PILL_WARMTH,
    HIT_PILL_AUTOSTR,
};

struct HitRect {
    HitId id = HIT_NONE;
    RectF rect{};
};

struct SliderDef {
    HitId sliderId;
    HitId pillId;
    const wchar_t* label;
    float minV;
    float maxV;
    float defV;
    float* ptr;
    RectF trackRect;
};

static inline float ClampF(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static void AddRoundRect(GraphicsPath& path, float x, float y, float w, float h, float r) {
    float d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d <= 0.0f) {
        path.AddRectangle(RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

static void DrawRoundBox(Graphics& g, float x, float y, float w, float h, float r,
                         Color fill, Color border, float bw = 1.0f) {
    GraphicsPath p;
    AddRoundRect(p, x, y, w, h, r);
    if (fill.GetA() > 0) {
        SolidBrush br(fill);
        g.FillPath(&br, &p);
    }
    if (border.GetA() > 0 && bw > 0.0f) {
        Pen pen(border, bw);
        g.DrawPath(&pen, &p);
    }
}

static void DrawChevron(Graphics& g, float cx, float cy, float sz, Color col) {
    Pen pen(col, 1.4f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);
    PointF pts[3] = {
        { cx - sz, cy - sz * 0.45f },
        { cx,      cy + sz * 0.45f },
        { cx + sz, cy - sz * 0.45f },
    };
    g.DrawLines(&pen, pts, 3);
}

static std::wstring DetectFont() {
    HDC hdc = GetDC(nullptr);
    bool found = false;
    auto proc = [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) -> int {
        *reinterpret_cast<bool*>(lp) = true;
        return 0;
    };
    LOGFONTW lf{};
    wcscpy_s(lf.lfFaceName, L"Segoe UI Variable Text");
    EnumFontFamiliesExW(hdc, &lf, proc, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, hdc);
    return found ? L"Segoe UI Variable Text" : L"Segoe UI";
}

class LumaGradeApp {
public:
    explicit LumaGradeApp(HINSTANCE hInst) : m_hInst(hInst) {
        GdiplusStartupInput in;
        GdiplusStartup(&m_gdipToken, &in, nullptr);
        LoadConfig(m_cfg);
        m_fontName = DetectFont();
        m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        InitSliders();
    }

    ~LumaGradeApp() {
        RemoveTray();
        if (m_hIconBig) DestroyIcon(m_hIconBig);
        if (m_hIconSmall) DestroyIcon(m_hIconSmall);
        if (m_gdipToken) GdiplusShutdown(m_gdipToken);
    }

    bool Create(bool startHidden = false) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = StaticWndProc;
        wc.hInstance = m_hInst;
        wc.lpszClassName = kWndClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(m_hInst, MAKEINTRESOURCEW(IDI_APPICON));
        wc.hIconSm = static_cast<HICON>(LoadImageW(m_hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
        wc.hbrBackground = nullptr;
        RegisterClassExW(&wc);

        m_hIconBig = static_cast<HICON>(LoadImageW(m_hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 64, 64, LR_DEFAULTCOLOR));
        m_hIconSmall = static_cast<HICON>(LoadImageW(m_hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 24, 24, LR_DEFAULTCOLOR));

        HDC sdc = GetDC(nullptr);
        m_dpi = GetDeviceCaps(sdc, LOGPIXELSX);
        ReleaseDC(nullptr, sdc);
        m_scale = static_cast<float>(m_dpi) / 96.0f;

        RECT rc{ 0, 0, static_cast<int>(kBaseW * m_scale), static_cast<int>(kBaseH * m_scale) };
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        AdjustWindowRectEx(&rc, style, FALSE, 0);

        int winW = rc.right - rc.left;
        int winH = rc.bottom - rc.top;

        MONITORINFO mi{ sizeof(mi) };
        HMONITOR hm = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        GetMonitorInfoW(hm, &mi);
        int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - winW) / 2;
        int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - winH) / 2;

        m_hwnd = CreateWindowExW(
            0, kWndClass, L"LumaGrade", style,
            x, y, winW, winH,
            nullptr, nullptr, m_hInst, this
        );
        if (!m_hwnd) return false;

        // Native dark titlebar & rounded corners (Win11)
        BOOL dark = TRUE;
        if (FAILED(DwmSetWindowAttribute(m_hwnd, 20, &dark, sizeof(dark)))) {
            DwmSetWindowAttribute(m_hwnd, 19, &dark, sizeof(dark));
        }
        int corner = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(m_hwnd, 33, &corner, sizeof(corner));

        if (m_hIconBig)   SendMessageW(m_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(m_hIconBig));
        if (m_hIconSmall) SendMessageW(m_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(m_hIconSmall));

        AddTray();
        RegisterHotKey(m_hwnd, HK_TOGGLE, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'B');
        RegisterHotKey(m_hwnd, HK_UP,     MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_UP);
        RegisterHotKey(m_hwnd, HK_DOWN,   MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_DOWN);
        RegisterHotKey(m_hwnd, HK_RESET,  MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'R');

        if (!startHidden) {
            ShowWindow(m_hwnd, SW_SHOW);
            UpdateWindow(m_hwnd);
        }

        // Start fast adaptive timer (~3 FPS)
        SetTimer(m_hwnd, TIMER_SCENE, 350, nullptr);
        OnTick();
        return true;
    }

    int Run() {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

private:
    HINSTANCE m_hInst = nullptr;
    HWND m_hwnd = nullptr;
    HICON m_hIconBig = nullptr;
    HICON m_hIconSmall = nullptr;
    ULONG_PTR m_gdipToken = 0;
    UINT m_dpi = 96;
    float m_scale = 1.0f;
    std::wstring m_fontName;
    UINT m_taskbarCreated = 0;

    AppConfig m_cfg;
    DisplayEngine m_engine;
    SceneAnalyzer m_analyzer;
    std::wstring m_statusMsg = L"Ready \u00B7 press Auto Optimize";

    bool m_trayAdded = false;
    bool m_quitting = false;
    ULONGLONG m_lastDragApply = 0;

    std::vector<HitRect> m_hits;
    SliderDef m_sliders[6]{};
    HitId m_hoverId = HIT_NONE;
    int m_dragSliderIdx = -1;

    void InitSliders() {
        m_sliders[0] = { HIT_SLIDER_BRIGHT,   HIT_PILL_BRIGHT,   L"Brightness",  0.70f, 1.35f, 1.00f, &m_cfg.params.brightness,   {} };
        m_sliders[1] = { HIT_SLIDER_GAMMA,    HIT_PILL_GAMMA,    L"Gamma",       0.55f, 1.40f, 1.00f, &m_cfg.params.gamma,        {} };
        m_sliders[2] = { HIT_SLIDER_SHADOW,   HIT_PILL_SHADOW,   L"Shadow Lift", 0.00f, 0.18f, 0.00f, &m_cfg.params.shadowLift,   {} };
        m_sliders[3] = { HIT_SLIDER_CONTRAST, HIT_PILL_CONTRAST, L"Contrast",   -0.20f, 0.50f, 0.00f, &m_cfg.params.contrast,     {} };
        m_sliders[4] = { HIT_SLIDER_WARMTH,   HIT_PILL_WARMTH,   L"Warmth",     -0.30f, 0.30f, 0.00f, &m_cfg.params.warmth,       {} };
        m_sliders[5] = { HIT_SLIDER_AUTOSTR,  HIT_PILL_AUTOSTR,  L"Auto Adapt",  0.00f, 1.00f, 0.65f, &m_cfg.params.autoStrength, {} };
    }

    const MonitorInfo* TargetMonitor() const {
        const auto& mons = m_engine.Monitors();
        if (mons.empty()) return nullptr;
        if (m_cfg.monitor != L"ALL") {
            for (const auto& m : mons) {
                if (m.deviceName == m_cfg.monitor) return &m;
            }
        }
        for (const auto& m : mons) {
            if (m.isPrimary) return &m;
        }
        return &mons[0];
    }

    std::wstring FormatSliderValue(int idx, float v) const {
        wchar_t buf[32]{};
        switch (idx) {
            case 0: swprintf_s(buf, L"%d%%", static_cast<int>(v * 100.0f + 0.5f)); break;
            case 1: swprintf_s(buf, L"%.2f", v); break;
            case 2: swprintf_s(buf, L"+%d%%", static_cast<int>(v * 100.0f + 0.5f)); break;
            case 3: swprintf_s(buf, L"%+d%%", static_cast<int>(std::round(v * 100.0f))); break;
            case 4: {
                int n = static_cast<int>(std::round(v * 100.0f));
                if (std::abs(n) <= 1) return L"0";
                swprintf_s(buf, L"%+d%s", n, n > 0 ? L"W" : L"C");
                break;
            }
            case 5: swprintf_s(buf, L"%d%%", static_cast<int>(v * 100.0f + 0.5f)); break;
        }
        return buf;
    }

    void AddTray() {
        if (m_trayAdded) return;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = m_hwnd;
        nid.uID = 1;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = m_hIconSmall ? m_hIconSmall : LoadIconW(m_hInst, MAKEINTRESOURCEW(IDI_APPICON));
        wcscpy_s(nid.szTip, L"LumaGrade - Display Brightener");
        Shell_NotifyIconW(NIM_ADD, &nid);
        m_trayAdded = true;
    }

    void RemoveTray() {
        if (!m_trayAdded) return;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = m_hwnd;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        m_trayAdded = false;
    }

    void ShowTrayMenu() {
        POINT pt{};
        GetCursorPos(&pt);
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, IDM_OPEN,   L"Open LumaGrade");
        SetMenuDefaultItem(menu, IDM_OPEN, FALSE);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_AUTO,   L"Auto Optimize");
        AppendMenuW(menu, MF_STRING, IDM_TOGGLE, m_cfg.enabled ? L"Pause" : L"Resume");
        AppendMenuW(menu, MF_STRING, IDM_RESET,  L"Reset Display");
        AppendMenuW(menu, MF_STRING | (m_cfg.launchOnStartup ? MF_CHECKED : 0), IDM_STARTUP, L"Launch on Startup");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_QUIT,   L"Quit");
        SetForegroundWindow(m_hwnd);
        TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, m_hwnd, nullptr);
        DestroyMenu(menu);
    }

    void RestoreWindow() {
        ShowWindow(m_hwnd, SW_SHOW);
        ShowWindow(m_hwnd, SW_RESTORE);
        SetForegroundWindow(m_hwnd);
    }

    void ApplyNow() {
        if (!m_cfg.enabled) return;
        float bR = 1, bG = 1, bB = 1;
        GradeParams eff = m_analyzer.ComputeEffective(m_cfg.params, m_cfg.autoEnabled, m_analyzer.LastStats(), bR, bG, bB);
        m_engine.Apply(eff, m_cfg.monitor, bR, bG, bB);
    }

    void OnTick() {
        if (m_cfg.enabled) {
            SceneStats st = m_analyzer.Sample(TargetMonitor());
            float bR = 1, bG = 1, bB = 1;
            GradeParams eff = m_analyzer.ComputeEffective(m_cfg.params, m_cfg.autoEnabled, st, bR, bG, bB);
            m_engine.Apply(eff, m_cfg.monitor, bR, bG, bB);
        }
        if (IsWindowVisible(m_hwnd)) {
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }

    void AutoOptimizeNow() {
        SceneStats st = m_analyzer.Sample(TargetMonitor());
        m_analyzer.ResetSmoothing();
        GradeParams p = m_cfg.params;
        if (st.isProtected || st.avgLuma < 0.24f) {
            p = { 1.15f, 0.82f, 0.02f, 0.24f, 0.03f, 0.70f };
            m_statusMsg = L"Optimized for dark scene";
        } else if (st.avgLuma < 0.42f) {
            p = { 1.11f, 0.88f, 0.00f, 0.20f, 0.02f, 0.65f };
            m_statusMsg = L"Optimized for dim display";
        } else if (st.avgLuma < 0.66f) {
            p = { 1.07f, 0.92f, 0.00f, 0.16f, 0.01f, 0.60f };
            m_statusMsg = L"Optimized \u00B7 balanced & crisp";
        } else {
            p = { 1.02f, 0.97f, 0.00f, 0.10f, 0.00f, 0.50f };
            m_statusMsg = L"Bright scene \u00B7 kept natural";
        }
        m_cfg.params = p;
        m_cfg.enabled = true;
        m_cfg.autoEnabled = true;
        m_cfg.presetIndex = 0;
        SaveConfig(m_cfg);
        ApplyNow();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void ResetDisplay() {
        m_cfg.enabled = false;
        m_cfg.presetIndex = 4; // Natural
        m_cfg.params = GetPresetParams(4);
        m_analyzer.ResetSmoothing();
        m_engine.RestoreAll(true);
        m_statusMsg = L"Display reset to normal";
        SaveConfig(m_cfg);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void ToggleEnabled() {
        m_cfg.enabled = !m_cfg.enabled;
        if (!m_cfg.enabled) {
            m_engine.RestoreAll(true);
            m_statusMsg = L"Paused \u00B7 normal display";
        } else {
            ApplyNow();
            m_statusMsg = L"Active";
        }
        SaveConfig(m_cfg);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void ApplyPreset(int idx) {
        m_cfg.presetIndex = idx;
        m_cfg.params = GetPresetParams(idx);
        m_cfg.enabled = (idx != 4);
        m_analyzer.ResetSmoothing();
        if (idx == 4) {
            m_engine.RestoreAll(true);
            m_statusMsg = L"Natural \u00B7 default display";
        } else {
            m_cfg.enabled = true;
            ApplyNow();
            m_statusMsg = std::wstring(L"Preset: ") + GetPresetName(idx);
        }
        SaveConfig(m_cfg);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void ShowDisplayMenu(const RectF& anchor) {
        POINT pt{ static_cast<int>(anchor.X), static_cast<int>(anchor.GetBottom() + 4) };
        ClientToScreen(m_hwnd, &pt);
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING | (m_cfg.monitor == L"ALL" ? MF_CHECKED : 0), 1000, L"All Displays (Synced)");
        const auto& mons = m_engine.Monitors();
        for (size_t i = 0; i < mons.size(); ++i) {
            UINT fl = MF_STRING | (m_cfg.monitor == mons[i].deviceName ? MF_CHECKED : 0);
            AppendMenuW(menu, fl, 1001 + static_cast<UINT>(i), mons[i].label.c_str());
        }
        int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, m_hwnd, nullptr);
        DestroyMenu(menu);
        if (cmd == 1000) {
            m_cfg.monitor = L"ALL";
            SaveConfig(m_cfg);
            ApplyNow();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        } else if (cmd >= 1001 && cmd - 1001 < static_cast<int>(mons.size())) {
            m_cfg.monitor = mons[cmd - 1001].deviceName;
            SaveConfig(m_cfg);
            ApplyNow();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }

    void ShowPresetMenu(const RectF& anchor) {
        POINT pt{ static_cast<int>(anchor.X), static_cast<int>(anchor.Y - 4) };
        ClientToScreen(m_hwnd, &pt);
        HMENU menu = CreatePopupMenu();
        for (int i = 0; i < 5; ++i) {
            UINT fl = MF_STRING | (m_cfg.presetIndex == i ? MF_CHECKED : 0);
            AppendMenuW(menu, fl, 2000 + i, GetPresetName(i));
        }
        int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN, pt.x, pt.y, 0, m_hwnd, nullptr);
        DestroyMenu(menu);
        if (cmd >= 2000 && cmd < 2005) {
            ApplyPreset(cmd - 2000);
        }
    }

    void Quit() {
        m_quitting = true;
        KillTimer(m_hwnd, TIMER_SCENE);
        UnregisterHotKey(m_hwnd, HK_TOGGLE);
        UnregisterHotKey(m_hwnd, HK_UP);
        UnregisterHotKey(m_hwnd, HK_DOWN);
        UnregisterHotKey(m_hwnd, HK_RESET);
        SaveConfig(m_cfg);
        m_engine.RestoreAll(true);
        RemoveTray();
        DestroyWindow(m_hwnd);
    }

    void Paint(HDC hdc) {
        RECT cr{};
        GetClientRect(m_hwnd, &cr);
        int cw = cr.right - cr.left;
        int ch = cr.bottom - cr.top;
        if (cw <= 0 || ch <= 0) return;

        // Offscreen double buffer for zero flicker
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, cw, ch);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);

        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);

        // Scale cleanly to logical kBaseW x kBaseH
        float sx = static_cast<float>(cw) / kBaseW;
        float sy = static_cast<float>(ch) / kBaseH;
        g.ScaleTransform(sx, sy);

        // Pure neutral dark palette (exact MultiAudioOutput aesthetic)
        const Color cBg(255, 16, 17, 19);         // #101113
        const Color cPanel(255, 22, 23, 27);      // #16171B
        const Color cCard(255, 27, 28, 32);       // #1B1C20
        const Color cBorder(255, 45, 46, 52);     // #2D2E34
        const Color cBorderHi(255, 76, 78, 86);   // #4C4E56
        const Color cText(255, 244, 245, 247);    // #F4F5F7
        const Color cText2(255, 160, 163, 170);   // #A0A3AA
        const Color cText3(255, 108, 111, 119);   // #6C6F77
        const Color cWhite(255, 242, 243, 245);   // #F2F3F5
        const Color cInk(255, 16, 17, 19);
        const Color cTrack(255, 56, 58, 66);

        SolidBrush bgBr(cBg);
        g.FillRectangle(&bgBr, 0.0f, 0.0f, static_cast<float>(kBaseW), static_cast<float>(kBaseH));

        FontFamily ff(m_fontName.c_str());
        Font fTitle(&ff, 13.5f, FontStyleBold, UnitPoint);
        Font fSub(&ff, 8.6f, FontStyleRegular, UnitPoint);
        Font fCaps(&ff, 7.6f, FontStyleBold, UnitPoint);
        Font fBadge(&ff, 7.2f, FontStyleBold, UnitPoint);
        Font fBtn(&ff, 9.2f, FontStyleBold, UnitPoint);
        Font fBtnReg(&ff, 8.7f, FontStyleRegular, UnitPoint);
        Font fCard(&ff, 9.6f, FontStyleBold, UnitPoint);
        Font fSlider(&ff, 8.8f, FontStyleRegular, UnitPoint);
        Font fVal(&ff, 8.8f, FontStyleBold, UnitPoint);
        Font fPill(&ff, 7.9f, FontStyleRegular, UnitPoint);

        SolidBrush tBr(cText), t2Br(cText2), t3Br(cText3), inkBr(cInk), wBr(cWhite);

        StringFormat sfLeft;  sfLeft.SetAlignment(StringAlignmentNear);   sfLeft.SetLineAlignment(StringAlignmentCenter); sfLeft.SetTrimming(StringTrimmingEllipsisCharacter); sfLeft.SetFormatFlags(StringFormatFlagsNoWrap);
        StringFormat sfCenter; sfCenter.SetAlignment(StringAlignmentCenter); sfCenter.SetLineAlignment(StringAlignmentCenter); sfCenter.SetFormatFlags(StringFormatFlagsNoWrap);
        StringFormat sfRight; sfRight.SetAlignment(StringAlignmentFar);   sfRight.SetLineAlignment(StringAlignmentCenter); sfRight.SetFormatFlags(StringFormatFlagsNoWrap);

        m_hits.clear();

        // ── HEADER ──────────────────────────────────────────────────────────
        float px = 18.0f;
        float rightEdge = kBaseW - 18.0f;

        // Framed rounded-square app icon (exact MultiAudioOutput look)
        DrawRoundBox(g, px, 16.0f, 40.0f, 40.0f, 10.0f, cPanel, cBorder, 1.0f);
        if (m_hIconBig) {
            DrawIconEx(mem,
                       static_cast<int>((px + 7.0f) * sx),
                       static_cast<int>(23.0f * sy),
                       m_hIconBig,
                       static_cast<int>(26.0f * sx),
                       static_cast<int>(26.0f * sy),
                       0, nullptr, DI_NORMAL);
        }

        // Title + Status badge + Subtitle
        g.DrawString(L"LumaGrade", -1, &fTitle, RectF(px + 50.0f, 16.0f, 120.0f, 22.0f), &sfLeft, &tBr);

        const wchar_t* badgeTxt = m_cfg.enabled ? L"ACTIVE" : L"READY";
        Color badgeBg = m_cfg.enabled ? cWhite : Color(255, 34, 36, 42);
        Color badgeFg = m_cfg.enabled ? cInk : cText2;
        DrawRoundBox(g, px + 150.0f, 19.0f, 48.0f, 17.0f, 8.5f, badgeBg, m_cfg.enabled ? cWhite : Color(255, 48, 50, 58), 1.0f);
        SolidBrush bFg(badgeFg);
        g.DrawString(badgeTxt, -1, &fBadge, RectF(px + 150.0f, 19.0f, 48.0f, 17.0f), &sfCenter, &bFg);

        g.DrawString(m_statusMsg.c_str(), -1, &fSub, RectF(px + 50.0f, 38.0f, 210.0f, 17.0f), &sfLeft, &t3Br);

        // Power icon button (right)
        RectF rPow(rightEdge - 34.0f, 19.0f, 34.0f, 34.0f);
        m_hits.push_back({ HIT_POWER, rPow });
        DrawRoundBox(g, rPow.X, rPow.Y, rPow.Width, rPow.Height, 9.0f,
                     m_hoverId == HIT_POWER ? Color(255, 38, 40, 47) : cPanel,
                     m_hoverId == HIT_POWER ? cBorderHi : cBorder, 1.0f);
        // Clean power symbol
        Pen powPen(m_cfg.enabled ? cWhite : cText3, 1.6f);
        powPen.SetStartCap(LineCapRound); powPen.SetEndCap(LineCapRound);
        g.DrawArc(&powPen, rPow.X + 10.5f, rPow.Y + 10.5f, 13.0f, 13.0f, -55.0f, 290.0f);
        g.DrawLine(&powPen, rPow.X + 17.0f, rPow.Y + 9.0f, rPow.X + 17.0f, rPow.Y + 16.0f);

        // Primary white "Auto Optimize" pill button
        RectF rAuto(rPow.X - 114.0f, 19.0f, 106.0f, 34.0f);
        m_hits.push_back({ HIT_AUTO_OPT, rAuto });
        DrawRoundBox(g, rAuto.X, rAuto.Y, rAuto.Width, rAuto.Height, 9.0f,
                     m_hoverId == HIT_AUTO_OPT ? Color(255, 255, 255, 255) : cWhite, cWhite, 1.0f);
        g.DrawString(L"Auto Optimize", -1, &fBtn, rAuto, &sfCenter, &inkBr);

        // Header divider
        Pen divPen(Color(255, 31, 32, 37), 1.0f);
        g.DrawLine(&divPen, 0.0f, 70.0f, static_cast<float>(kBaseW), 70.0f);

        // ── TOOLBAR ROW (DISPLAY + dropdown + Reset + Pause) ────────────────
        g.DrawString(L"DISPLAY", -1, &fCaps, RectF(px, 84.0f, 54.0f, 28.0f), &sfLeft, &t3Br);

        RectF rPause(rightEdge - 58.0f, 84.0f, 58.0f, 28.0f);
        m_hits.push_back({ HIT_PAUSE_BTN, rPause });
        DrawRoundBox(g, rPause.X, rPause.Y, rPause.Width, rPause.Height, 7.0f,
                     m_hoverId == HIT_PAUSE_BTN ? Color(255, 38, 40, 47) : cPanel,
                     m_hoverId == HIT_PAUSE_BTN ? cBorderHi : cBorder, 1.0f);
        g.DrawString(m_cfg.enabled ? L"Pause" : L"Resume", -1, &fBtnReg, rPause, &sfCenter, &tBr);

        RectF rReset(rPause.X - 62.0f, 84.0f, 56.0f, 28.0f);
        m_hits.push_back({ HIT_RESET_BTN, rReset });
        DrawRoundBox(g, rReset.X, rReset.Y, rReset.Width, rReset.Height, 7.0f,
                     m_hoverId == HIT_RESET_BTN ? Color(255, 38, 40, 47) : cPanel,
                     m_hoverId == HIT_RESET_BTN ? cBorderHi : cBorder, 1.0f);
        g.DrawString(L"Reset", -1, &fBtnReg, rReset, &sfCenter, &tBr);

        RectF rDisp(px + 56.0f, 84.0f, (rReset.X - 8.0f) - (px + 56.0f), 28.0f);
        m_hits.push_back({ HIT_DISPLAY_DD, rDisp });
        DrawRoundBox(g, rDisp.X, rDisp.Y, rDisp.Width, rDisp.Height, 6.0f, cPanel,
                     m_hoverId == HIT_DISPLAY_DD ? cBorderHi : cBorder, 1.0f);
        std::wstring dispText = L"All Displays (Primary)";
        if (m_cfg.monitor != L"ALL") {
            for (const auto& m : m_engine.Monitors()) {
                if (m.deviceName == m_cfg.monitor) { dispText = m.label; break; }
            }
        }
        g.DrawString(dispText.c_str(), -1, &fBtnReg, RectF(rDisp.X + 10.0f, rDisp.Y, rDisp.Width - 28.0f, rDisp.Height), &sfLeft, &tBr);
        DrawChevron(g, rDisp.GetRight() - 14.0f, rDisp.Y + rDisp.Height * 0.5f, 4.0f, cText2);

        // ── CARD 1: LUMINANCE (Brightness, Gamma, Shadow Lift) ──────────────
        float cardW = rightEdge - px;
        float c1Y = 126.0f, c1H = 172.0f;
        DrawRoundBox(g, px, c1Y, cardW, c1H, 10.0f, cCard, m_cfg.enabled ? cBorderHi : cBorder, 1.0f);

        // Check badge
        DrawRoundBox(g, px + 14.0f, c1Y + 13.0f, 18.0f, 18.0f, 5.0f,
                     m_cfg.enabled ? cWhite : Color(255, 36, 38, 44),
                     m_cfg.enabled ? cWhite : Color(255, 70, 72, 80), 1.0f);
        if (m_cfg.enabled) {
            Pen chk(cInk, 2.0f);
            chk.SetStartCap(LineCapRound); chk.SetEndCap(LineCapRound); chk.SetLineJoin(LineJoinRound);
            PointF cp[3] = { { px + 18.2f, c1Y + 22.0f }, { px + 21.5f, c1Y + 25.5f }, { px + 27.6f, c1Y + 18.5f } };
            g.DrawLines(&chk, cp, 3);
        }
        g.DrawString(L"Luminance & Brightness", -1, &fCard, RectF(px + 40.0f, c1Y + 11.0f, 200.0f, 22.0f), &sfLeft, &tBr);
        g.DrawString(m_cfg.enabled ? m_analyzer.LastStats().label.c_str() : L"Normal", -1, &fSub,
                     RectF(rightEdge - 140.0f, c1Y + 11.0f, 126.0f, 22.0f), &sfRight, &t3Br);

        auto drawSliderRow = [&](int idx, float y) {
            SliderDef& s = m_sliders[idx];
            RectF rPill(px + 14.0f, y, 78.0f, 24.0f);
            m_hits.push_back({ s.pillId, rPill });
            DrawRoundBox(g, rPill.X, rPill.Y, rPill.Width, rPill.Height, 12.0f,
                         m_hoverId == s.pillId ? Color(255, 42, 44, 52) : Color(255, 20, 21, 25),
                         m_hoverId == s.pillId ? cBorderHi : Color(255, 48, 50, 57), 1.0f);
            g.DrawString(s.label, -1, &fPill, rPill, &sfCenter, &t2Br);

            float tX = rPill.GetRight() + 14.0f;
            float tW = (rightEdge - 66.0f) - tX;
            float cy = y + 12.0f;
            s.trackRect = RectF(tX, cy - 11.0f, tW, 22.0f);
            m_hits.push_back({ s.sliderId, s.trackRect });

            float frac = ClampF((*s.ptr - s.minV) / (s.maxV - s.minV), 0.0f, 1.0f);
            float tx = tX + frac * tW;

            // Track background & active white fill
            DrawRoundBox(g, tX, cy - 2.0f, tW, 4.0f, 2.0f, cTrack, Color(0, 0, 0, 0), 0.0f);
            if (tx > tX + 2.0f) {
                DrawRoundBox(g, tX, cy - 2.0f, tx - tX, 4.0f, 2.0f, Color(255, 216, 218, 222), Color(0, 0, 0, 0), 0.0f);
            }

            // Crisp ring thumb (exact MultiAudioOutput slider knob)
            bool hot = (m_hoverId == s.sliderId || m_dragSliderIdx == idx);
            float tr = hot ? 7.2f : 6.0f;
            SolidBrush thumbIn(cCard);
            Pen thumbOut(cWhite, hot ? 3.2f : 2.8f);
            g.FillEllipse(&thumbIn, tx - tr, cy - tr, tr * 2.0f, tr * 2.0f);
            g.DrawEllipse(&thumbOut, tx - tr, cy - tr, tr * 2.0f, tr * 2.0f);

            std::wstring vStr = FormatSliderValue(idx, *s.ptr);
            g.DrawString(vStr.c_str(), -1, &fVal, RectF(rightEdge - 60.0f, y, 46.0f, 24.0f), &sfRight, &tBr);
        };

        drawSliderRow(0, c1Y + 46.0f);
        drawSliderRow(1, c1Y + 88.0f);
        drawSliderRow(2, c1Y + 130.0f);

        // ── CARD 2: COLOR & ADAPTIVE (Contrast, Warmth, Auto Adapt) ─────────
        float c2Y = c1Y + c1H + 12.0f, c2H = 172.0f;
        DrawRoundBox(g, px, c2Y, cardW, c2H, 10.0f, cCard, cBorder, 1.0f);

        DrawRoundBox(g, px + 14.0f, c2Y + 13.0f, 18.0f, 18.0f, 5.0f,
                     Color(255, 36, 38, 44), Color(255, 70, 72, 80), 1.0f);
        g.FillEllipse(&wBr, px + 20.0f, c2Y + 19.0f, 6.0f, 6.0f);
        g.DrawString(L"Color & Scene Adapt", -1, &fCard, RectF(px + 40.0f, c2Y + 11.0f, 200.0f, 22.0f), &sfLeft, &tBr);
        g.DrawString(L"Deep Blacks \u00B7 No Washout", -1, &fSub, RectF(rightEdge - 170.0f, c2Y + 11.0f, 156.0f, 22.0f), &sfRight, &t3Br);

        drawSliderRow(3, c2Y + 46.0f);
        drawSliderRow(4, c2Y + 88.0f);
        drawSliderRow(5, c2Y + 130.0f);

        // ── BOTTOM UTILITY BAR ──────────────────────────────────────────────
        g.DrawLine(&divPen, 0.0f, 494.0f, static_cast<float>(kBaseW), 494.0f);
        g.DrawString(L"PRESET", -1, &fCaps, RectF(px, 504.0f, 44.0f, 28.0f), &sfLeft, &t3Br);

        RectF rPreset(px + 46.0f, 504.0f, 94.0f, 28.0f);
        m_hits.push_back({ HIT_PRESET_DD, rPreset });
        DrawRoundBox(g, rPreset.X, rPreset.Y, rPreset.Width, rPreset.Height, 6.0f, cPanel,
                     m_hoverId == HIT_PRESET_DD ? cBorderHi : cBorder, 1.0f);
        g.DrawString(GetPresetName(m_cfg.presetIndex), -1, &fBtnReg,
                     RectF(rPreset.X + 9.0f, rPreset.Y, rPreset.Width - 26.0f, rPreset.Height), &sfLeft, &tBr);
        DrawChevron(g, rPreset.GetRight() - 13.0f, rPreset.Y + rPreset.Height * 0.5f, 3.8f, cText2);

        auto drawToggle = [&](HitId id, float x, float w, const wchar_t* text, bool on) {
            RectF r(x, 506.0f, w, 24.0f);
            m_hits.push_back({ id, r });
            DrawRoundBox(g, x, 509.0f, 30.0f, 18.0f, 9.0f,
                         on ? cWhite : Color(255, 36, 38, 44),
                         on ? cWhite : Color(255, 64, 66, 74), 1.0f);
            float tx = on ? (x + 15.0f) : (x + 3.0f);
            SolidBrush tb(on ? cInk : cWhite);
            g.FillEllipse(&tb, tx, 512.0f, 12.0f, 12.0f);
            g.DrawString(text, -1, &fSub, RectF(x + 35.0f, 506.0f, w - 35.0f, 24.0f), &sfLeft, on ? &tBr : &t2Br);
        };

        drawToggle(HIT_TOGGLE_AUTO,    rightEdge - 246.0f, 70.0f, L"Auto",    m_cfg.autoEnabled);
        drawToggle(HIT_TOGGLE_TRAY,    rightEdge - 168.0f, 66.0f, L"Tray",    m_cfg.minimizeToTray);
        drawToggle(HIT_TOGGLE_STARTUP, rightEdge - 92.0f,  92.0f, L"Startup", m_cfg.launchOnStartup);

        BitBlt(hdc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteObject(bmp);
        DeleteDC(mem);
    }

    PointF ClientToLogical(LPARAM lp) const {
        RECT cr{};
        GetClientRect(m_hwnd, &cr);
        float cw = std::max(1.0f, static_cast<float>(cr.right - cr.left));
        float ch = std::max(1.0f, static_cast<float>(cr.bottom - cr.top));
        float x = static_cast<float>(static_cast<short>(LOWORD(lp))) * (kBaseW / cw);
        float y = static_cast<float>(static_cast<short>(HIWORD(lp))) * (kBaseH / ch);
        return PointF(x, y);
    }

    HitId HitTest(const PointF& pt) const {
        for (const auto& h : m_hits) {
            if (h.rect.Contains(pt)) return h.id;
        }
        return HIT_NONE;
    }

    void UpdateSliderFromPoint(int idx, const PointF& pt, bool forceApply = false) {
        if (idx < 0 || idx >= 6) return;
        SliderDef& s = m_sliders[idx];
        float t = ClampF((pt.X - s.trackRect.X) / std::max(1.0f, s.trackRect.Width), 0.0f, 1.0f);
        *s.ptr = s.minV + t * (s.maxV - s.minV);
        m_cfg.presetIndex = 5; // Custom
        if (!m_cfg.enabled) m_cfg.enabled = true;

        // Instant visual repaint, throttled gamma driver update (~30 FPS) for zero lag!
        InvalidateRect(m_hwnd, nullptr, FALSE);
        UpdateWindow(m_hwnd);
        ULONGLONG now = GetTickCount64();
        if (forceApply || (now - m_lastDragApply) >= 34) {
            m_lastDragApply = now;
            ApplyNow();
        }
    }

    void ToggleStartup() {
        bool next = !m_cfg.launchOnStartup;
        if (SetStartupEnabled(next)) {
            m_cfg.launchOnStartup = next;
            m_statusMsg = next ? L"Launch on startup enabled" : L"Launch on startup disabled";
            SaveConfig(m_cfg);
        } else {
            m_statusMsg = L"Could not update startup setting";
        }
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    LRESULT WndProc(UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == m_taskbarCreated && m_taskbarCreated != 0) {
            m_trayAdded = false;
            AddTray();
            return 0;
        }

        switch (msg) {
            case WM_ERASEBKGND:
                return 1;

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(m_hwnd, &ps);
                Paint(hdc);
                EndPaint(m_hwnd, &ps);
                return 0;
            }

            case WM_TIMER:
                if (wp == TIMER_SCENE) OnTick();
                return 0;

            case WM_HOTKEY:
                if (wp == HK_TOGGLE) ToggleEnabled();
                else if (wp == HK_RESET) ResetDisplay();
                else if (wp == HK_UP) {
                    m_cfg.enabled = true;
                    m_cfg.params.brightness = ClampF(m_cfg.params.brightness + 0.03f, 0.70f, 1.35f);
                    m_cfg.params.gamma = ClampF(m_cfg.params.gamma - 0.025f, 0.55f, 1.40f);
                    m_cfg.presetIndex = 5;
                    SaveConfig(m_cfg);
                    ApplyNow();
                    InvalidateRect(m_hwnd, nullptr, FALSE);
                } else if (wp == HK_DOWN) {
                    m_cfg.enabled = true;
                    m_cfg.params.brightness = ClampF(m_cfg.params.brightness - 0.03f, 0.70f, 1.35f);
                    m_cfg.params.gamma = ClampF(m_cfg.params.gamma + 0.025f, 0.55f, 1.40f);
                    m_cfg.presetIndex = 5;
                    SaveConfig(m_cfg);
                    ApplyNow();
                    InvalidateRect(m_hwnd, nullptr, FALSE);
                }
                return 0;

            case WM_MOUSEMOVE: {
                PointF pt = ClientToLogical(lp);
                if (m_dragSliderIdx >= 0) {
                    UpdateSliderFromPoint(m_dragSliderIdx, pt);
                    return 0;
                }
                HitId h = HitTest(pt);
                if (h != m_hoverId) {
                    m_hoverId = h;
                    SetCursor(LoadCursorW(nullptr, h != HIT_NONE ? IDC_HAND : IDC_ARROW));
                    InvalidateRect(m_hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_LBUTTONDOWN: {
                PointF pt = ClientToLogical(lp);
                HitId h = HitTest(pt);
                if (h >= HIT_SLIDER_BRIGHT && h <= HIT_SLIDER_AUTOSTR) {
                    m_dragSliderIdx = h - HIT_SLIDER_BRIGHT;
                    SetCapture(m_hwnd);
                    UpdateSliderFromPoint(m_dragSliderIdx, pt, true);
                    return 0;
                }
                switch (h) {
                    case HIT_AUTO_OPT: AutoOptimizeNow(); break;
                    case HIT_POWER:
                    case HIT_PAUSE_BTN: ToggleEnabled(); break;
                    case HIT_RESET_BTN: ResetDisplay(); break;
                    case HIT_DISPLAY_DD: {
                        for (const auto& hr : m_hits) {
                            if (hr.id == HIT_DISPLAY_DD) { ShowDisplayMenu(hr.rect); break; }
                        }
                        break;
                    }
                    case HIT_PRESET_DD: {
                        for (const auto& hr : m_hits) {
                            if (hr.id == HIT_PRESET_DD) { ShowPresetMenu(hr.rect); break; }
                        }
                        break;
                    }
                    case HIT_TOGGLE_AUTO:
                        m_cfg.autoEnabled = !m_cfg.autoEnabled;
                        m_analyzer.ResetSmoothing();
                        SaveConfig(m_cfg);
                        ApplyNow();
                        InvalidateRect(m_hwnd, nullptr, FALSE);
                        break;
                    case HIT_TOGGLE_TRAY:
                        m_cfg.minimizeToTray = !m_cfg.minimizeToTray;
                        SaveConfig(m_cfg);
                        InvalidateRect(m_hwnd, nullptr, FALSE);
                        break;
                    case HIT_TOGGLE_STARTUP:
                        ToggleStartup();
                        break;
                    default:
                        if (h >= HIT_PILL_BRIGHT && h <= HIT_PILL_AUTOSTR) {
                            int idx = h - HIT_PILL_BRIGHT;
                            *m_sliders[idx].ptr = m_sliders[idx].defV;
                            m_cfg.presetIndex = 5;
                            SaveConfig(m_cfg);
                            ApplyNow();
                            InvalidateRect(m_hwnd, nullptr, FALSE);
                        }
                        break;
                }
                return 0;
            }

            case WM_LBUTTONUP:
                if (m_dragSliderIdx >= 0) {
                    m_dragSliderIdx = -1;
                    ReleaseCapture();
                    ApplyNow();
                    SaveConfig(m_cfg);
                    InvalidateRect(m_hwnd, nullptr, FALSE);
                }
                return 0;

            case WM_TRAYICON:
                if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) RestoreWindow();
                else if (lp == WM_RBUTTONUP) ShowTrayMenu();
                return 0;

            case WM_COMMAND:
                switch (LOWORD(wp)) {
                    case IDM_OPEN:    RestoreWindow(); break;
                    case IDM_AUTO:    AutoOptimizeNow(); break;
                    case IDM_TOGGLE:  ToggleEnabled(); break;
                    case IDM_RESET:   ResetDisplay(); break;
                    case IDM_STARTUP: ToggleStartup(); break;
                    case IDM_QUIT:    Quit(); break;
                }
                return 0;

            case WM_CLOSE:
                if (!m_quitting && m_cfg.minimizeToTray) {
                    ShowWindow(m_hwnd, SW_HIDE);
                    return 0;
                }
                Quit();
                return 0;

            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(m_hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        LumaGradeApp* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = reinterpret_cast<LumaGradeApp*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<LumaGradeApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->WndProc(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }
};

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR cmdLine, int) {
    SetCurrentProcessExplicitAppUserModelID(L"LumaGrade.Native.App");
    bool startHidden = (cmdLine && wcsstr(cmdLine, L"--tray") != nullptr);
    LumaGradeApp app(hInst);
    if (!app.Create(startHidden)) return 1;
    return app.Run();
}
