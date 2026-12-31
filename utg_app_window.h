#pragma once
// Authentic UTG Browser Desktop Application Window (focused, lean timer edition).
// Features:
//   - Smooth FIFA-style staggered 3-block right-to-left broadcast wipe starting on frame 1
//   - 2 clean tabs: dashboard | settings (UI SFX plays ONLY when switching tabs)
//   - Live percentage favor card, net differential, live speed, and >40 violations
//   - Clean 2-round progress tracker (timed classic rounds played + runner vs. tagger time)
//   - Editable hotkeys & SFX toggle in settings

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "overlay_common.h"
#include "summary_sounds.h"

namespace utg_speed {

enum class AppTab { Dashboard = 0, Settings = 1 };

enum HotkeySlot {
    HK_PAUSE = 0,
    HK_LOCK  = 1,
    HK_END   = 2,
    HK_RESET = 3,
    HK_CALIB = 4,
    HK_SHOT  = 5,
    HK_COPY  = 6,
    HK_COUNT = 7
};

inline std::string vkToKeyName(int vk) {
    if (vk >= VK_F1 && vk <= VK_F12) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= 'A' && vk <= 'Z') return std::string(1, static_cast<char>(vk));
    if (vk >= '0' && vk <= '9') return std::string(1, static_cast<char>(vk));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "NUM" + std::to_string(vk - VK_NUMPAD0);
    switch (vk) {
        case VK_INSERT:    return "INS";
        case VK_DELETE:    return "DEL";
        case VK_HOME:      return "HOME";
        case VK_END:       return "END";
        case VK_PRIOR:     return "PGUP";
        case VK_NEXT:      return "PGDN";
        case VK_SPACE:     return "SPACE";
        case VK_TAB:       return "TAB";
        case VK_OEM_3:     return "~";
        case VK_OEM_MINUS: return "-";
        case VK_OEM_PLUS:  return "=";
        case VK_OEM_4:     return "[";
        case VK_OEM_6:     return "]";
        default:           return "KEY" + std::to_string(vk);
    }
}

inline std::string vkToLowerKeyName(int vk) {
    std::string s = vkToKeyName(vk);
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

struct AppActions {
    bool requestCalibrate = false;
    bool requestScreenshot = false;
    bool requestEndMatch = false;
    bool requestResetSession = false;
    bool requestToggleSfx = false;
    int  reboundSlot = -1;
    int  reboundVk = 0;
};

struct AppUiSnapshot {
    bool robloxLocked = false;
    std::string captureBackend = "DXGI";

    bool bannerCalibrated = false;
    bool speedCalibrated = false;
    bool menuCalibrated = false;
    bool roleCalibrated = false;
    bool waitingRoleSwitch = false;

    bool sessionActive = false;
    bool inRound = false;
    bool roundLive = false;
    bool isTimedClassic = false;
    bool inPreStartLockout = false;
    bool isPaused = false;
    bool isRunner = true;
    std::string statusBanner = "armed & ready";
    std::string statusDetail = "start a classic or infinite classic round to track";

    double runnerSec = 0.0;
    double taggerSec = 0.0;
    double penaltySec = 0.0;
    int    violations = 0;
    int    currentSpeed = -1;
    int    clockSeconds = -1;
    int    roundsPlayed = 0;

    bool sfxEnabled = true;
    std::array<int, HK_COUNT> hotkeys = {VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7};

    bool visuallyDiffersFrom(const AppUiSnapshot& o) const {
        return robloxLocked != o.robloxLocked ||
               captureBackend != o.captureBackend ||
               bannerCalibrated != o.bannerCalibrated ||
               speedCalibrated != o.speedCalibrated ||
               menuCalibrated != o.menuCalibrated ||
               roleCalibrated != o.roleCalibrated ||
               waitingRoleSwitch != o.waitingRoleSwitch ||
               sessionActive != o.sessionActive ||
               inRound != o.inRound ||
               roundLive != o.roundLive ||
               isTimedClassic != o.isTimedClassic ||
               inPreStartLockout != o.inPreStartLockout ||
               isPaused != o.isPaused ||
               isRunner != o.isRunner ||
               statusBanner != o.statusBanner ||
               statusDetail != o.statusDetail ||
               static_cast<int>(std::lround(runnerSec * 10.0)) != static_cast<int>(std::lround(o.runnerSec * 10.0)) ||
               static_cast<int>(std::lround(taggerSec * 10.0)) != static_cast<int>(std::lround(o.taggerSec * 10.0)) ||
               static_cast<int>(std::lround(penaltySec * 10.0)) != static_cast<int>(std::lround(o.penaltySec * 10.0)) ||
               violations != o.violations ||
               currentSpeed != o.currentSpeed ||
               clockSeconds != o.clockSeconds ||
               roundsPlayed != o.roundsPlayed ||
               sfxEnabled != o.sfxEnabled ||
               hotkeys != o.hotkeys;
    }
};

class UtgAppWindow {
public:
    static constexpr int   WIN_W = 740;
    static constexpr int   WIN_H = 518;
    static constexpr float INTRO_DURATION_SEC = 0.65f;

    ~UtgAppWindow() { destroy(); }

    bool init() {
        if (hwnd_) return true;

        HINSTANCE hInst = GetModuleHandleA(nullptr);
        const char* clsName = "UTG_Timer_MainApp_WndClass";

        WNDCLASSEXA wc{};
        wc.cbSize = sizeof(WNDCLASSEXA);
        wc.lpfnWndProc = staticWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = clsName;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        RegisterClassExA(&wc);

        int screenW = GetSystemMetrics(SM_CXSCREEN);
        int screenH = GetSystemMetrics(SM_CYSCREEN);
        int wx = std::max(20, (screenW - WIN_W) / 2);
        int wy = std::max(20, (screenH - WIN_H) / 2);

        hwnd_ = CreateWindowExA(
            0, clsName, "UTG Timer", WS_POPUP | WS_VISIBLE | WS_MINIMIZEBOX,
            wx, wy, WIN_W, WIN_H,
            nullptr, nullptr, hInst, this);
        if (!hwnd_) return false;

        if (!createTopDownDibPair(WIN_W, WIN_H,
                                  memDC_, dib_, oldBmp_, pixels_,
                                  textDC_, textDib_, oldTextBmp_, textPixels_)) {
            destroy();
            return false;
        }

        wipeBuf_.assign(static_cast<size_t>(WIN_W) * WIN_H * 4, 0);

        const char* face = sharedUtgFontFace().c_str();

        fontTab_   = CreateFontA(-14, 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontUrl_   = CreateFontA(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontHero_  = CreateFontA(-24, 0, 0, 0, FW_BOLD,   TRUE,  FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontHead_  = CreateFontA(-16, 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontBody_  = CreateFontA(-14, 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontSmall_ = CreateFontA(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);

        // Defer intro start timestamp until the first actual rendered frame so startup work
        // never eats the beginning of the FIFA wipe animation!
        introActive_  = true;
        introStarted_ = false;

        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        return true;
    }

    bool isClosed() const { return closed_; }
    bool isPlayingIntro() const { return introActive_; }
    bool isCapturingInput() const { return capturingHotkeySlot_ >= 0; }
    bool isFocused() const { return hwnd_ && GetForegroundWindow() == hwnd_; }

    AppActions tick(const AppUiSnapshot& snap) {
        AppActions actions{};
        if (!hwnd_ || closed_) return actions;

        MSG msg{};
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                closed_ = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        if (closed_) return actions;

        actions = pendingActions_;
        pendingActions_ = AppActions{};

        auto now = std::chrono::steady_clock::now();
        if (introActive_ && !introStarted_) {
            introStarted_ = true;
            startTime_ = now;
            lastRender_ = std::chrono::steady_clock::time_point{};
        }

        float elapsed = std::chrono::duration<float>(now - startTime_).count();
        if (introActive_ && elapsed >= INTRO_DURATION_SEC) {
            introActive_ = false;
            dirty_ = true;
        }

        bool iconic = (IsIconic(hwnd_) != FALSE);
        if (!iconic) {
            bool focused = (GetForegroundWindow() == hwnd_);
            bool snapChanged = (!hasLastSnap_) || snap.visuallyDiffersFrom(lastSnap_);
            int sinceLastMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now - lastRender_).count());

            bool shouldRender = false;
            if (introActive_) {
                shouldRender = (sinceLastMs >= 14);
            } else if (dirty_) {
                shouldRender = true;
            } else if (focused) {
                shouldRender = (sinceLastMs >= 50) || (snapChanged && sinceLastMs >= 32);
            } else {
                // In background (playing Roblox): only redraw when displayed stats change (capped at ~5 FPS)
                shouldRender = snapChanged && (sinceLastMs >= 180);
            }

            if (shouldRender) {
                render(snap, elapsed);
                if (introActive_) {
                    applyStartupFifaWipe(elapsed / INTRO_DURATION_SEC);
                }
                blitToWindow();
                lastSnap_ = snap;
                hasLastSnap_ = true;
                dirty_ = false;
                lastRender_ = now;
            }
        }
        return actions;
    }

private:
    struct HitBtn {
        int id = 0;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };

    enum BtnId {
        BTN_NONE = 0,
        BTN_CLOSE = 1,
        BTN_MINIMIZE = 2,
        BTN_TAB_DASH = 10,
        BTN_TAB_SETTINGS = 12,
        BTN_CALIBRATE = 20,
        BTN_SCREENSHOT = 21,
        BTN_END_MATCH = 22,
        BTN_RESET_SESSION = 23,
        BTN_TOGGLE_SFX = 30,
        BTN_HK_BASE = 40 // 40..45
    };

    HWND hwnd_ = nullptr;
    HDC memDC_ = nullptr, textDC_ = nullptr;
    HBITMAP dib_ = nullptr, textDib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr, oldTextBmp_ = nullptr;
    uint8_t* pixels_ = nullptr;
    uint8_t* textPixels_ = nullptr;
    std::vector<uint8_t> wipeBuf_;

    HFONT fontTab_ = nullptr, fontUrl_ = nullptr, fontHero_ = nullptr;
    HFONT fontHead_ = nullptr, fontBody_ = nullptr, fontSmall_ = nullptr;

    AppTab activeTab_ = AppTab::Dashboard;
    bool closed_ = false;
    bool dirty_ = true;
    bool introActive_ = true;
    bool introStarted_ = false;
    int hoverBtn_ = BTN_NONE;
    std::vector<HitBtn> buttons_;
    AppActions pendingActions_{};
    int capturingHotkeySlot_ = -1;
    AppUiSnapshot lastSnap_{};
    bool hasLastSnap_ = false;

    std::chrono::steady_clock::time_point startTime_{};
    std::chrono::steady_clock::time_point lastRender_{};

    static LRESULT CALLBACK staticWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        UtgAppWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
            self = reinterpret_cast<UtgAppWindow*>(cs ? cs->lpCreateParams : nullptr);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<UtgAppWindow*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        }
        return self ? self->handleMsg(hwnd, msg, wp, lp) : DefWindowProcA(hwnd, msg, wp, lp);
    }

    int hitTestBtn(int mx, int my) const {
        for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
            if (mx >= it->x0 && mx <= it->x1 && my >= it->y0 && my <= it->y1) return it->id;
        }
        return BTN_NONE;
    }

    static bool isBindableVk(int vk) {
        if (vk >= VK_F1 && vk <= VK_F12) return true;
        if (vk >= 'A' && vk <= 'Z') return true;
        if (vk >= '0' && vk <= '9') return true;
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return true;
        switch (vk) {
            case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
            case VK_PRIOR:  case VK_NEXT:   case VK_OEM_3:
            case VK_OEM_MINUS: case VK_OEM_PLUS: case VK_OEM_4: case VK_OEM_6:
                return true;
            default:
                return false;
        }
    }

    LRESULT handleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CLOSE:
            case WM_DESTROY:
                closed_ = true;
                return 0;

            case WM_MOUSEMOVE: {
                int mx = static_cast<int>(static_cast<int16_t>(lp & 0xFFFF));
                int my = static_cast<int>(static_cast<int16_t>((lp >> 16) & 0xFFFF));
                int hb = hitTestBtn(mx, my);
                if (hb != hoverBtn_) {
                    hoverBtn_ = hb;
                    dirty_ = true;
                }
                return 0;
            }

            case WM_LBUTTONDOWN: {
                int mx = static_cast<int>(static_cast<int16_t>(lp & 0xFFFF));
                int my = static_cast<int>(static_cast<int16_t>((lp >> 16) & 0xFFFF));
                int hb = hitTestBtn(mx, my);

                if (capturingHotkeySlot_ >= 0 && hb != (BTN_HK_BASE + capturingHotkeySlot_)) {
                    capturingHotkeySlot_ = -1;
                    dirty_ = true;
                }

                if (hb == BTN_NONE) {
                    if (my >= 0 && my <= 42) {
                        ReleaseCapture();
                        SendMessageA(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                    }
                    return 0;
                }

                // ONLY tab switches play SFX inside the desktop app; everywhere else is silent!
                if (hb == BTN_CLOSE) {
                    closed_ = true;
                } else if (hb == BTN_MINIMIZE) {
                    ShowWindow(hwnd, SW_MINIMIZE);
                } else if (hb == BTN_TAB_DASH) {
                    if (activeTab_ != AppTab::Dashboard) { activeTab_ = AppTab::Dashboard; playUiTabSound(); dirty_ = true; }
                } else if (hb == BTN_TAB_SETTINGS) {
                    if (activeTab_ != AppTab::Settings) { activeTab_ = AppTab::Settings; playUiTabSound(); dirty_ = true; }
                } else if (hb == BTN_CALIBRATE) {
                    pendingActions_.requestCalibrate = true;
                } else if (hb == BTN_SCREENSHOT) {
                    pendingActions_.requestScreenshot = true;
                } else if (hb == BTN_END_MATCH) {
                    pendingActions_.requestEndMatch = true;
                } else if (hb == BTN_RESET_SESSION) {
                    pendingActions_.requestResetSession = true;
                } else if (hb == BTN_TOGGLE_SFX) {
                    pendingActions_.requestToggleSfx = true;
                } else if (hb >= BTN_HK_BASE && hb < BTN_HK_BASE + HK_COUNT) {
                    capturingHotkeySlot_ = hb - BTN_HK_BASE;
                    dirty_ = true;
                }
                return 0;
            }

            case WM_KEYDOWN:
            case WM_SYSKEYDOWN: {
                if (capturingHotkeySlot_ >= 0) {
                    int vk = static_cast<int>(wp);
                    if (vk == VK_ESCAPE) {
                        capturingHotkeySlot_ = -1;
                        dirty_ = true;
                    } else if (isBindableVk(vk)) {
                        pendingActions_.reboundSlot = capturingHotkeySlot_;
                        pendingActions_.reboundVk = vk;
                        capturingHotkeySlot_ = -1;
                        dirty_ = true;
                    }
                    return 0;
                }
                break;
            }

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                if (memDC_) BitBlt(hdc, 0, 0, WIN_W, WIN_H, memDC_, 0, 0, SRCCOPY);
                EndPaint(hwnd, &ps);
                return 0;
            }
        }
        return DefWindowProcA(hwnd, msg, wp, lp);
    }

    // Staggered right-to-left 3-block FIFA broadcast wipe on startup (runs cleanly from t = 0..1)
    void applyStartupFifaWipe(float animT) {
        std::memcpy(wipeBuf_.data(), pixels_, static_cast<size_t>(WIN_W) * WIN_H * 4);
        const float slant = 0.24f;
        const float cy = WIN_H * 0.5f;
        const float maxOff = cy * slant + 16.0f;
        const float startU = WIN_W + maxOff;
        const float endU   = -maxOff;
        const float span   = startU - endU;

        float e1 = easeOutQuart((animT - 0.000f) / 0.340f);
        float e2 = easeOutQuart((animT - 0.080f) / 0.340f);
        float e3 = easeOutQuart((animT - 0.160f) / 0.340f);
        float e4 = easeOutQuart((animT - 0.235f) / 0.385f);

        float f1 = startU - e1 * span;
        float f2 = startU - e2 * span;
        float f3 = startU - e3 * span;
        float f4 = startU - e4 * span;

        for (int y = 0; y < WIN_H; ++y) {
            float yOff = (y + 0.5f - cy) * slant;
            const uint8_t* srcRow = wipeBuf_.data() + static_cast<size_t>(y) * WIN_W * 4;
            uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * WIN_W * 4;
            for (int x = 0; x < WIN_W; ++x) {
                float pxU = (x + 0.5f) - yOff;
                float m1 = (e1 > 0.001f) ? std::clamp((pxU - f1) + 0.6f, 0.0f, 1.0f) : 0.0f;
                if (m1 <= 0.001f) {
                    setPremul(dstRow + x * 4, 24, 28, 38, 255);
                    continue;
                }
                float m4 = (e4 > 0.001f) ? std::clamp((pxU - f4) + 0.6f, 0.0f, 1.0f) : 0.0f;
                if (m4 >= 0.999f) {
                    std::memcpy(dstRow + x * 4, srcRow + x * 4, 4);
                    continue;
                }
                float m2 = (e2 > 0.001f) ? std::clamp((pxU - f2) + 0.6f, 0.0f, 1.0f) : 0.0f;
                float m3 = (e3 > 0.001f) ? std::clamp((pxU - f3) + 0.6f, 0.0f, 1.0f) : 0.0f;

                float r = 52.0f * (1.0f - m2) + 248.0f * (m2 - m3) + 236.0f * m3;
                float g = 132.0f * (1.0f - m2) + 250.0f * (m2 - m3) + 56.0f * m3;
                float b = 250.0f * (1.0f - m2) + 255.0f * (m2 - m3) + 64.0f * m3;

                float cB = srcRow[x * 4 + 0], cG = srcRow[x * 4 + 1], cR = srcRow[x * 4 + 2];
                float oR = r * (1.0f - m4) + cR * m4;
                float oG = g * (1.0f - m4) + cG * m4;
                float oB = b * (1.0f - m4) + cB * m4;
                setPremul(dstRow + x * 4, clampByte(oR), clampByte(oG), clampByte(oB), 255);
            }
        }
    }

    void drawText(const std::string& text, HFONT font, RECT rc, UINT alignFlags,
                  uint8_t r, uint8_t g, uint8_t b, int outlineRad = 0)
    {
        if (!textDC_ || !textPixels_ || text.empty()) return;
        int pad = outlineRad + 2;
        int x0 = std::max(0, static_cast<int>(rc.left) - pad);
        int x1 = std::min(WIN_W, static_cast<int>(rc.right) + pad + 4);
        int y0 = std::max(0, static_cast<int>(rc.top) - pad);
        int y1 = std::min(WIN_H, static_cast<int>(rc.bottom) + pad + 2);
        if (x1 <= x0 || y1 <= y0) return;

        for (int y = y0; y < y1; ++y) {
            std::memset(textPixels_ + (static_cast<size_t>(y) * WIN_W + x0) * 4, 0,
                        static_cast<size_t>(x1 - x0) * 4);
        }

        HGDIOBJ oldF = SelectObject(textDC_, font);
        SetBkMode(textDC_, TRANSPARENT);
        SetTextColor(textDC_, RGB(255, 255, 255));
        RECT drawRc = rc;
        DrawTextA(textDC_, text.c_str(), static_cast<int>(text.size()), &drawRc,
                  alignFlags | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(textDC_, oldF);

        if (outlineRad > 0) {
            for (int y = y0; y < y1; ++y) {
                uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * WIN_W * 4;
                for (int x = x0; x < x1; ++x) {
                    uint8_t maxCov = 0;
                    for (int dy = -outlineRad; dy <= outlineRad; ++dy) {
                        int sy = y + dy;
                        if (sy < y0 || sy >= y1) continue;
                        const uint8_t* srcRow = textPixels_ + static_cast<size_t>(sy) * WIN_W * 4;
                        for (int dx = -outlineRad; dx <= outlineRad; ++dx) {
                            if (dx * dx + dy * dy > outlineRad * outlineRad + 1) continue;
                            int sx = x + dx;
                            if (sx < x0 || sx >= x1) continue;
                            uint8_t cov = srcRow[sx * 4 + 1];
                            if (cov > maxCov) maxCov = cov;
                        }
                    }
                    if (maxCov > 10) blendPremul(dstRow + x * 4, 18, 20, 26, maxCov);
                }
            }
        }

        for (int y = y0; y < y1; ++y) {
            const uint8_t* srcRow = textPixels_ + static_cast<size_t>(y) * WIN_W * 4;
            uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * WIN_W * 4;
            for (int x = x0; x < x1; ++x) {
                uint8_t cov = srcRow[x * 4 + 1];
                if (cov > 0) blendPremul(dstRow + x * 4, r, g, b, cov);
            }
        }
    }

    void drawPillButton(int id, int x0, int y0, int x1, int y1, const std::string& label,
                        uint8_t bgR, uint8_t bgG, uint8_t bgB, uint8_t fgR, uint8_t fgG, uint8_t fgB)
    {
        buttons_.push_back({id, x0, y0, x1, y1});
        bool hov = (hoverBtn_ == id);
        uint8_t r = static_cast<uint8_t>(std::min(255, bgR + (hov ? 18 : 0)));
        uint8_t g = static_cast<uint8_t>(std::min(255, bgG + (hov ? 18 : 0)));
        uint8_t b = static_cast<uint8_t>(std::min(255, bgB + (hov ? 18 : 0)));
        drawRoundRectBuf(pixels_, WIN_W, WIN_H,
                         static_cast<float>(x0), static_cast<float>(y0 + 2),
                         static_cast<float>(x1), static_cast<float>(y1 + 2),
                         6.0f, true, 24, 26, 34, 65, 0.0f, 0, 0, 0, 0);
        drawRoundRectBuf(pixels_, WIN_W, WIN_H,
                         static_cast<float>(x0), static_cast<float>(y0),
                         static_cast<float>(x1), static_cast<float>(y1),
                         6.0f, true, r, g, b, 255, 2.0f, 22, 24, 30, 255);
        drawText(label, fontBody_, RECT{x0 + 4, y0, x1 - 4, y1 - 1}, DT_CENTER, fgR, fgG, fgB, 0);
    }

    static std::string fmtSec(double s) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1fs", s);
        return std::string(buf);
    }

    void renderChrome(const AppUiSnapshot& snap, float elapsed) {
        float stripeShift = std::fmod(elapsed * 22.0f, 44.0f);
        fillRectBuf(pixels_, WIN_W, WIN_H, 0, 0, WIN_W, 76, 242, 244, 248, 255);
        for (int y = 76; y < WIN_H; ++y) {
            uint8_t* row = pixels_ + static_cast<size_t>(y) * WIN_W * 4;
            float m = std::fmod(0.5f + (y + 0.5f - 76.0f) * 0.42f - stripeShift, 44.0f);
            if (m < 0.0f) m += 44.0f;
            for (int x = 0; x < WIN_W; ++x) {
                uint8_t c = (m < 18.0f) ? 245 : 253;
                uint8_t* p = row + x * 4;
                p[0] = static_cast<uint8_t>(c + 2); p[1] = c; p[2] = c; p[3] = 255;
                m += 1.0f;
                if (m >= 44.0f) m -= 44.0f;
            }
        }

        // Top Browser Tab Bar (2 clean tabs: dashboard | settings)
        fillRectBuf(pixels_, WIN_W, WIN_H, 0, 0, WIN_W, 42, 226, 230, 238, 255);
        fillRectBuf(pixels_, WIN_W, WIN_H, 0, 41, WIN_W, 43, 24, 26, 32, 255);

        struct TabDef { int id; AppTab tab; const char* label; int x0; int x1; };
        TabDef tabs[2] = {
            {BTN_TAB_DASH,     AppTab::Dashboard, "dashboard", 14, 164},
            {BTN_TAB_SETTINGS, AppTab::Settings,  "settings",  172, 322}
        };
        for (const auto& t : tabs) {
            buttons_.push_back({t.id, t.x0, 7, t.x1, 42});
            bool active = (activeTab_ == t.tab);
            bool hov = (hoverBtn_ == t.id);
            uint8_t bg = active ? 255 : (hov ? 242 : 214);
            drawRoundRectBuf(pixels_, WIN_W, WIN_H,
                             static_cast<float>(t.x0), 7.0f, static_cast<float>(t.x1), 44.0f,
                             7.0f, true, bg, bg, static_cast<uint8_t>(std::min(255, bg + 3)), 255,
                             2.0f, 24, 26, 32, 255);
            if (active) {
                fillRectBuf(pixels_, WIN_W, WIN_H, t.x0 + 2, 40, t.x1 - 2, 45, 255, 255, 255, 255);
            }
            drawText(t.label, fontTab_, RECT{t.x0, 9, t.x1, 41}, DT_CENTER,
                     active ? 20 : 88, active ? 22 : 92, active ? 28 : 104, 0);
        }

        // Minimize [-] & Close [X]
        buttons_.push_back({BTN_MINIMIZE, WIN_W - 70, 9, WIN_W - 42, 33});
        bool minHov = (hoverBtn_ == BTN_MINIMIZE);
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, WIN_W - 70.0f, 9.0f, WIN_W - 42.0f, 33.0f, 5.0f,
                         true, 255, minHov ? 222 : 204, minHov ? 110 : 82, 255, 2.0f, 22, 22, 22, 255);
        drawLineBuf(pixels_, WIN_W, WIN_H, WIN_W - 62.0f, 21.0f, WIN_W - 50.0f, 21.0f, 1.3f, 20, 20, 20);

        buttons_.push_back({BTN_CLOSE, WIN_W - 36, 9, WIN_W - 10, 33});
        bool clsHov = (hoverBtn_ == BTN_CLOSE);
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, WIN_W - 36.0f, 9.0f, WIN_W - 10.0f, 33.0f, 5.0f,
                         true, 255, clsHov ? 128 : 100, clsHov ? 128 : 100, 255, 2.0f, 22, 22, 22, 255);
        drawLineBuf(pixels_, WIN_W, WIN_H, WIN_W - 28.0f, 16.0f, WIN_W - 18.0f, 26.0f, 1.2f, 20, 20, 20);
        drawLineBuf(pixels_, WIN_W, WIN_H, WIN_W - 18.0f, 16.0f, WIN_W - 28.0f, 26.0f, 1.2f, 20, 20, 20);

        // Faux Browser Address Bar + Single Connection Status Pill
        fillRectBuf(pixels_, WIN_W, WIN_H, 0, 43, WIN_W, 76, 255, 255, 255, 255);
        fillRectBuf(pixels_, WIN_W, WIN_H, 0, 75, WIN_W, 77, 198, 202, 212, 255);

        drawRoundRectBuf(pixels_, WIN_W, WIN_H, 16.0f, 48.0f, 492.0f, 70.0f, 6.0f,
                         true, 240, 243, 248, 255, 1.6f, 165, 170, 182, 255);
        drawText("utg://timer", fontUrl_, RECT{26, 48, 486, 70}, DT_LEFT, 72, 78, 92, 0);

        bool locked = snap.robloxLocked;
        std::string connTxt = locked ? ("roblox: " + snap.captureBackend) : "waiting for roblox...";
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, 504.0f, 48.0f, WIN_W - 16.0f, 70.0f, 6.0f,
                         true, locked ? 222 : 255, locked ? 246 : 234, locked ? 230 : 214, 255,
                         1.6f, locked ? 38 : 196, locked ? 156 : 122, locked ? 82 : 34, 255);
        drawText(connTxt, fontSmall_, RECT{508, 48, WIN_W - 20, 70}, DT_CENTER,
                 locked ? 22 : 156, locked ? 118 : 82, locked ? 58 : 18, 0);

        // Crisp 2px outer black border
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, 0.5f, 0.5f, WIN_W - 0.5f, WIN_H - 0.5f, 2.0f,
                         false, 0, 0, 0, 0, 2.2f, 20, 22, 28, 255);
    }

    void renderDashboard(const AppUiSnapshot& snap) {
        // 1. Diagonal UTG Hero Status Banner (y = 88..162)
        float bx0 = 18.0f, by0 = 88.0f, bx1 = WIN_W - 18.0f, by1 = 162.0f;
        float c1[3], c2[3], c3[3];
        if (snap.sessionActive && snap.inRound && !snap.inPreStartLockout && !snap.isPaused) {
            if (snap.isRunner) {
                c1[0] = 56; c1[1] = 128; c1[2] = 246;
                c2[0] = 114; c2[1] = 166; c2[2] = 248;
                c3[0] = 206; c3[1] = 224; c3[2] = 252;
            } else {
                c1[0] = 238; c1[1] = 60; c1[2] = 66;
                c2[0] = 246; c2[1] = 126; c2[2] = 128;
                c3[0] = 250; c3[1] = 204; c3[2] = 204;
            }
        } else if (snap.inPreStartLockout || snap.isPaused || snap.waitingRoleSwitch || (snap.sessionActive && !snap.inRound)) {
            c1[0] = 236; c1[1] = 174; c1[2] = 36;
            c2[0] = 246; c2[1] = 206; c2[2] = 104;
            c3[0] = 252; c3[1] = 236; c3[2] = 188;
        } else {
            c1[0] = 74; c1[1] = 132; c1[2] = 228;
            c2[0] = 132; c2[1] = 176; c2[2] = 242;
            c3[0] = 216; c3[1] = 230; c3[2] = 250;
        }

        drawRoundRectBuf(pixels_, WIN_W, WIN_H, bx0 + 2, by0 + 3, bx1 + 2, by1 + 3, 9.0f,
                         true, 20, 24, 32, 55, 0.0f, 0, 0, 0, 0);
        for (int y = static_cast<int>(by0); y <= static_cast<int>(by1); ++y) {
            uint8_t* row = pixels_ + static_cast<size_t>(y) * WIN_W * 4;
            float py = y + 0.5f;
            for (int x = static_cast<int>(bx0); x <= static_cast<int>(bx1); ++x) {
                float px = x + 0.5f;
                float d = sdRoundRect(px, py, 0.5f * (bx0 + bx1), 0.5f * (by0 + by1),
                                      0.5f * (bx1 - bx0), 0.5f * (by1 - by0), 9.0f);
                float outCov = std::clamp(0.7f - d, 0.0f, 1.0f);
                if (outCov <= 0.001f) continue;
                float inCov = std::clamp(0.7f - (d + 2.2f), 0.0f, 1.0f);
                float u = (px - bx0) - (py - by0) * 0.65f;
                float tMid = std::clamp((u - 390.0f) + 0.5f, 0.0f, 1.0f);
                float tR   = std::clamp((u - 455.0f) + 0.5f, 0.0f, 1.0f);
                uint8_t r = clampByte(c1[0] * (1.0f - tMid) + c2[0] * (tMid - tR) + c3[0] * tR);
                uint8_t g = clampByte(c1[1] * (1.0f - tMid) + c2[1] * (tMid - tR) + c3[1] * tR);
                uint8_t b = clampByte(c1[2] * (1.0f - tMid) + c2[2] * (tMid - tR) + c3[2] * tR);
                if (inCov > 0.001f) blendPremul(row + x * 4, r, g, b, clampByte(255.0f * inCov));
                float bCov = std::clamp(outCov - inCov, 0.0f, 1.0f);
                if (bCov > 0.001f) blendPremul(row + x * 4, 22, 24, 30, clampByte(255.0f * bCov));
            }
        }

        drawText(snap.statusBanner, fontHero_, RECT{34, 94, 495, 130}, DT_LEFT, 255, 255, 255, 2);
        drawText(snap.statusDetail, fontSmall_, RECT{36, 132, 505, 156}, DT_LEFT, 255, 255, 255, 1);

        std::string modeTag = snap.isTimedClassic ? "timed classic" : "infinite classic";
        if (snap.clockSeconds >= 0) modeTag += " (" + std::to_string(snap.clockSeconds) + "s)";
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, 512.0f, 108.0f, WIN_W - 32.0f, 142.0f, 7.0f,
                         true, 255, 255, 255, 235, 1.8f, 24, 26, 32, 255);
        drawText(modeTag, fontBody_, RECT{516, 108, WIN_W - 36, 142}, DT_CENTER, 28, 32, 42, 0);

        // 2. Live Metrics Strip (Card 1 = Percentage Favor!) (y = 176..242)
        double effTagger = snap.taggerSec + snap.penaltySec;
        double effTotal  = snap.runnerSec + effTagger;
        int runPct = (effTotal > 0.01) ? static_cast<int>(std::lround(100.0 * snap.runnerSec / effTotal)) : 50;
        int tagPct = 100 - runPct;
        std::string favorVal = std::to_string(runPct) + "% / " + std::to_string(tagPct) + "%";

        double netDiff = snap.runnerSec - effTagger;
        char diffBuf[32];
        std::snprintf(diffBuf, sizeof(diffBuf), "%+.1fs", netDiff);
        std::string spdVal = (snap.currentSpeed >= 0) ? std::to_string(snap.currentSpeed) : "--";
        std::string violVal = (snap.violations > 0)
            ? (std::to_string(snap.violations) + "x (-" + fmtSec(snap.penaltySec) + ")")
            : "0 (clean)";

        struct CardDef { const char* lbl; std::string val; uint8_t r, g, b; };
        CardDef cards[4] = {
            {"percentage favor", favorVal, static_cast<uint8_t>(runPct >= 50 ? 34 : 210), static_cast<uint8_t>(runPct >= 50 ? 96 : 42), static_cast<uint8_t>(runPct >= 50 ? 210 : 48)},
            {"net differential", diffBuf,  static_cast<uint8_t>(netDiff >= 0.0 ? 30 : 210), static_cast<uint8_t>(netDiff >= 0.0 ? 112 : 42), static_cast<uint8_t>(netDiff >= 0.0 ? 225 : 48)},
            {"speed (cap 40)",   spdVal,   38, 42, 54},
            {">40 violations",   violVal,  static_cast<uint8_t>(snap.violations > 0 ? 210 : 26), static_cast<uint8_t>(snap.violations > 0 ? 40 : 142), static_cast<uint8_t>(snap.violations > 0 ? 40 : 70)}
        };
        int cw = 168, gap = 10, cx = 18;
        for (int i = 0; i < 4; ++i) {
            drawRoundRectBuf(pixels_, WIN_W, WIN_H,
                             static_cast<float>(cx), 176.0f, static_cast<float>(cx + cw), 242.0f,
                             7.0f, true, 255, 255, 255, 255, 1.8f, 130, 136, 148, 255);
            drawText(cards[i].lbl, fontSmall_, RECT{cx + 8, 182, cx + cw - 8, 202}, DT_CENTER, 108, 114, 128, 0);
            drawText(cards[i].val, fontHead_,  RECT{cx + 6, 204, cx + cw - 6, 236}, DT_CENTER, cards[i].r, cards[i].g, cards[i].b, 0);
            cx += cw + gap;
        }

        // 3. 2-Round LB 1v1 Match Progress Panel (Rounds Played + Runner vs. Tagger Time) (y = 256..368)
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, 18.0f, 256.0f, WIN_W - 18.0f, 368.0f, 8.0f,
                         true, 255, 255, 255, 255, 2.0f, 32, 36, 44, 255);
        fillRectBuf(pixels_, WIN_W, WIN_H, 20, 258, WIN_W - 20, 288, 238, 242, 250, 255);
        fillRectBuf(pixels_, WIN_W, WIN_H, 20, 287, WIN_W - 20, 289, 192, 198, 210, 255);

        std::string rHdr = "rounds played: " + std::to_string(snap.roundsPlayed) + " / 2";
        drawText(rHdr, fontBody_, RECT{32, 259, 360, 287}, DT_LEFT, 26, 30, 40, 0);
        std::string timeTxt = "runner: " + fmtSec(snap.runnerSec) + "   |   tagger: " + fmtSec(snap.taggerSec);
        drawText(timeTxt, fontSmall_, RECT{360, 259, WIN_W - 30, 287}, DT_RIGHT, 52, 88, 176, 0);

        // 2 bold UTG round cards (normal Timed Classic LB 1v1 rounds, 275s each)
        int pipW = 328, pipGap = 20, px = 32;
        for (int i = 1; i <= 2; ++i) {
            bool active  = (snap.isTimedClassic && snap.inRound && snap.roundLive && i == snap.roundsPlayed);
            bool waiting = (snap.isTimedClassic && snap.inRound && !snap.roundLive && i == snap.roundsPlayed + 1);
            bool done    = (i < snap.roundsPlayed) || (i == snap.roundsPlayed && !active && snap.roundsPlayed > 0);

            uint8_t bgR = active ? 62  : (waiting ? 255 : (done ? 222 : 244));
            uint8_t bgG = active ? 132 : (waiting ? 236 : (done ? 244 : 246));
            uint8_t bgB = active ? 248 : (waiting ? 190 : (done ? 230 : 250));
            uint8_t bdR = active ? 24  : (waiting ? 204 : (done ? 42  : 176));
            uint8_t bdG = active ? 26  : (waiting ? 138 : (done ? 156 : 182));
            uint8_t bdB = active ? 32  : (waiting ? 24  : (done ? 82  : 196));
            uint8_t txR = active ? 255 : (waiting ? 154 : (done ? 24  : 120));
            uint8_t txG = active ? 255 : (waiting ? 92  : (done ? 118 : 126));
            uint8_t txB = active ? 255 : (waiting ? 14  : (done ? 58  : 140));

            drawRoundRectBuf(pixels_, WIN_W, WIN_H,
                             static_cast<float>(px), 304.0f, static_cast<float>(px + pipW), 352.0f,
                             7.0f, true, bgR, bgG, bgB, 255, (active || waiting) ? 2.2f : 1.6f, bdR, bdG, bdB, 255);
            std::string pipLbl = "round " + std::to_string(i);
            std::string pipSub = active ? "live" : (waiting ? "wait 275" : (done ? "done" : "-"));
            drawText(pipLbl, fontBody_,  RECT{px + 4, 308, px + pipW - 4, 329}, DT_CENTER, txR, txG, txB, 0);
            drawText(pipSub, fontSmall_, RECT{px + 4, 329, px + pipW - 4, 348}, DT_CENTER, txR, txG, txB, 0);
            px += pipW + pipGap;
        }

        // 4. Calibration Status Pills (y = 382..412)
        std::string kCal = vkToKeyName(snap.hotkeys[HK_CALIB]);
        struct CalBadge { const char* name; bool ok; };
        CalBadge badges[4] = {
            {"banner", snap.bannerCalibrated},
            {"speed",  snap.speedCalibrated},
            {"role",   snap.roleCalibrated},
            {"menu",   snap.menuCalibrated}
        };
        int bx = 18;
        for (const auto& b : badges) {
            drawRoundRectBuf(pixels_, WIN_W, WIN_H,
                             static_cast<float>(bx), 382.0f, static_cast<float>(bx + 168), 412.0f, 6.0f,
                             true, b.ok ? 228 : 255, b.ok ? 248 : 238, b.ok ? 234 : 216, 255,
                             1.5f, b.ok ? 44 : 196, b.ok ? 154 : 132, b.ok ? 84 : 36, 255);
            std::string txt = std::string(b.name) + ": " + (b.ok ? "ok" : ("needs [" + kCal + "]"));
            drawText(txt, fontSmall_, RECT{bx + 4, 382, bx + 164, 412}, DT_CENTER,
                     b.ok ? 22 : 156, b.ok ? 114 : 84, b.ok ? 56 : 18, 0);
            bx += 178;
        }

        // 5. Action Buttons showing actual bound hotkeys (y = 428..478)
        std::string lblCal   = "[" + vkToKeyName(snap.hotkeys[HK_CALIB]) + "] calibrate";
        std::string lblShot  = "[" + vkToKeyName(snap.hotkeys[HK_SHOT])  + "] screenshot";
        std::string lblEnd   = "[" + vkToKeyName(snap.hotkeys[HK_END])   + "] end match";
        std::string lblReset = "[" + vkToKeyName(snap.hotkeys[HK_RESET]) + "] reset session";

        drawPillButton(BTN_CALIBRATE,     18,  428, 186, 476, lblCal,   72, 138, 250, 255, 255, 255);
        drawPillButton(BTN_SCREENSHOT,    196, 428, 364, 476, lblShot,  52, 178, 98,  255, 255, 255);
        drawPillButton(BTN_END_MATCH,     374, 428, 542, 476, lblEnd,   244, 176, 44, 32,  26,  14);
        drawPillButton(BTN_RESET_SESSION, 552, 428, 722, 476, lblReset, 238, 86,  86, 255, 255, 255);

        drawText("UNOFFICIAL tool - not associated with the official _create or UTG team",
                 fontSmall_, RECT{18, 486, WIN_W - 18, 510}, DT_CENTER, 118, 124, 138, 0);
    }

    void renderSettings(const AppUiSnapshot& snap) {
        // 1. Audio Card (y = 88..178)
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, 18.0f, 88.0f, WIN_W - 18.0f, 178.0f, 8.0f,
                         true, 255, 255, 255, 255, 2.0f, 32, 36, 44, 255);
        fillRectBuf(pixels_, WIN_W, WIN_H, 20, 90, WIN_W - 20, 120, 228, 238, 254, 255);
        drawText("audio", fontBody_, RECT{30, 91, 420, 119}, DT_LEFT, 30, 78, 182, 0);

        drawText("sound effects:", fontBody_, RECT{32, 132, 470, 166}, DT_LEFT, 32, 36, 46, 0);
        drawPillButton(BTN_TOGGLE_SFX, 560, 132, WIN_W - 32, 166,
                       snap.sfxEnabled ? "sfx: ON" : "sfx: OFF",
                       snap.sfxEnabled ? 52 : 196, snap.sfxEnabled ? 178 : 198, snap.sfxEnabled ? 98 : 206,
                       snap.sfxEnabled ? 255 : 64, snap.sfxEnabled ? 255 : 68, snap.sfxEnabled ? 255 : 78);

        // 2. Editable Hotkeys Card (y = 194..492)
        drawRoundRectBuf(pixels_, WIN_W, WIN_H, 18.0f, 194.0f, WIN_W - 18.0f, 492.0f, 8.0f,
                         true, 255, 255, 255, 255, 2.0f, 32, 36, 44, 255);
        fillRectBuf(pixels_, WIN_W, WIN_H, 20, 196, WIN_W - 20, 226, 236, 244, 236, 255);
        drawText("hotkeys  (click any keybind to rebind, Esc to cancel)", fontBody_, RECT{30, 197, WIN_W - 30, 225}, DT_LEFT, 28, 118, 62, 0);

        const char* hkLabels[HK_COUNT] = {
            "pause / close summary",
            "lock roblox window",
            "end match & show summary",
            "reset current session",
            "auto-calibrate hud",
            "screenshot results",
            "copy bot string"
        };

        for (int i = 0; i < HK_COUNT; ++i) {
            int col = i / 4;
            int row = i % 4;
            int x0 = (col == 0) ? 32 : 380;
            int y0 = 238 + row * 61;
            int x1 = x0 + 328;
            int y1 = y0 + 48;

            drawRoundRectBuf(pixels_, WIN_W, WIN_H, static_cast<float>(x0), static_cast<float>(y0),
                             static_cast<float>(x1), static_cast<float>(y1),
                             6.0f, true, 246, 248, 252, 255, 1.5f, 184, 190, 202, 255);
            drawText(hkLabels[i], fontBody_, RECT{x0 + 12, y0, x1 - 118, y1}, DT_LEFT, 36, 40, 50, 0);

            bool listening = (capturingHotkeySlot_ == i);
            std::string keyLbl = listening ? "press key..." : vkToKeyName(snap.hotkeys[i]);
            drawPillButton(BTN_HK_BASE + i, x1 - 112, y0 + 7, x1 - 8, y1 - 7, keyLbl,
                           listening ? 244 : 72, listening ? 176 : 138, listening ? 44 : 250,
                           listening ? 28 : 255, listening ? 24 : 255, listening ? 12 : 255);
        }
    }

    void render(const AppUiSnapshot& snap, float elapsed) {
        if (!pixels_) return;
        buttons_.clear();
        renderChrome(snap, elapsed);
        if (activeTab_ == AppTab::Dashboard) renderDashboard(snap);
        else                                 renderSettings(snap);
    }

    void blitToWindow() {
        if (!hwnd_ || !memDC_) return;
        HDC hdc = GetDC(hwnd_);
        if (hdc) {
            BitBlt(hdc, 0, 0, WIN_W, WIN_H, memDC_, 0, 0, SRCCOPY);
            ReleaseDC(hwnd_, hdc);
        }
    }

    void destroy() {
        if (memDC_ && oldBmp_) SelectObject(memDC_, oldBmp_);
        if (textDC_ && oldTextBmp_) SelectObject(textDC_, oldTextBmp_);
        if (fontTab_)   DeleteObject(fontTab_);
        if (fontUrl_)   DeleteObject(fontUrl_);
        if (fontHero_)  DeleteObject(fontHero_);
        if (fontHead_)  DeleteObject(fontHead_);
        if (fontBody_)  DeleteObject(fontBody_);
        if (fontSmall_) DeleteObject(fontSmall_);
        if (dib_)       DeleteObject(dib_);
        if (textDib_)   DeleteObject(textDib_);
        if (memDC_)     DeleteDC(memDC_);
        if (textDC_)    DeleteDC(textDC_);
        if (hwnd_)      DestroyWindow(hwnd_);
        hwnd_ = nullptr; memDC_ = nullptr; textDC_ = nullptr;
        dib_ = nullptr; textDib_ = nullptr;
        oldBmp_ = nullptr; oldTextBmp_ = nullptr;
        fontTab_ = fontUrl_ = fontHero_ = fontHead_ = fontBody_ = fontSmall_ = nullptr;
        pixels_ = nullptr; textPixels_ = nullptr;
    }
};

} // namespace utg_speed

#endif // _WIN32
