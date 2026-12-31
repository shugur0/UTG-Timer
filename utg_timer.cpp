#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <string>
#include <thread>
#include <vector>

#include "clock_scanner.h"
#include "dxgi_capture.h"
#include "favor_overlay.h"
#include "match_verify.h"
#include "session_state.h"
#include "speed_templates.h"
#include "summary_overlay.h"
#include "utg_app_window.h"

using namespace utg_speed;
using Clock = std::chrono::high_resolution_clock;

// ============================================================================
// Ruleset & Detection Constants
// ============================================================================
constexpr float MENU_HUE_TOL              = 26.0f;
constexpr int   ROUND_END_BUFFER_MS       = 1200;  // Absence before entering map-switch downtime

constexpr int   SPEED_CAP                 = 40;
constexpr float SPEED_VIOLATION_SEC       = 0.75f; // Sustained non-burst time > SPEED_CAP
constexpr float SPEED_BURST_DECEL_UPS     = 10.0f; // Legal burst deceleration threshold
constexpr float SPEED_DECEL_WIN_SEC       = 0.25f;
constexpr float SPEED_UNREADABLE_SEC      = 0.15f;
constexpr float SPEED_PENALTY_INITIAL_SEC = 30.0f;
constexpr float SPEED_PENALTY_PER_SEC     = 5.0f;

// ============================================================================
// Core State & Configuration Structs
// ============================================================================
enum class CalibState { Idle, WaitForTagger, WaitForRunner };

struct CalibrationConfig {
    int   bannerX = 0, bannerY = 0, bannerH = 0;
    int   roleX = 71, roleY = 924;
    int   pauseX = -1, pauseY = -1;
    int   speedOriginX = 0, speedOriginY = 0;
    float speedDigitH = 0.0f;
    float menuHue = 224.0f;
    bool  roleCalibrated = false;
    bool  sfxEnabled = true;
    std::array<int, HK_COUNT> hotkeys = {VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7};

    void save() const {
        std::ofstream out("utg_config.txt");
        if (!out.is_open()) return;
        out << bannerX << " " << bannerY << "\n"
            << roleX << " " << roleY << "\n"
            << pauseX << " " << pauseY << "\n"
            << speedOriginX << " " << speedOriginY << " " << speedDigitH << "\n"
            << "CFG " << bannerH << " " << std::fixed << std::setprecision(1) << menuHue
            << " " << (sfxEnabled ? 1 : 0) << "\n"
            << "KEYS " << hotkeys[0] << " " << hotkeys[1] << " " << hotkeys[2]
            << " " << hotkeys[3] << " " << hotkeys[4] << " " << hotkeys[5] << " " << hotkeys[6] << "\n";
    }

    void load(SpeedometerScanner& speedScanner, ClassicBannerScanner& bannerScanner) {
        std::ifstream in("utg_config.txt");
        if (!in.is_open()) return;
        if (in >> bannerX >> bannerY >> roleX >> roleY >> pauseX >> pauseY) {
            roleCalibrated = (roleX >= 0 && roleY >= 0);
        }
        if (in >> speedOriginX >> speedOriginY >> speedDigitH) {
            if (speedDigitH >= 8.0f) {
                speedScanner.setCalibration(speedOriginX, speedOriginY, speedDigitH);
            }
        }
        std::string tag;
        while (in >> tag) {
            if (tag == "CFG" || (tag.size() >= 2 && tag[0] == 'V')) {
                int bh = 0;
                float mh = 224.0f;
                if (in >> bh >> mh) {
                    bannerH = bh;
                    menuHue = mh;
                    if (tag != "V12") {
                        int sfx = 1;
                        if (in >> sfx) sfxEnabled = (sfx != 0);
                    }
                    if (bannerH >= 8) bannerScanner.setCalibration(bannerX, bannerY, bannerH);
                }
            } else if (tag == "KEYS") {
                std::string rest;
                std::getline(in, rest);
                std::istringstream ks(rest);
                for (int i = 0; i < HK_COUNT; ++i) {
                    int val = 0;
                    if (!(ks >> val)) break;
                    if (val > 0 && val < 255) hotkeys[i] = val;
                }
            }
        }
    }
};

struct HotkeyEdge {
    bool wasDown = false;
    bool triggered(int vk, bool suppressed) {
        if (suppressed || vk <= 0) { wasDown = false; return false; }
        bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
        bool edge = down && !wasDown;
        wasDown = down;
        return edge;
    }
};

// ============================================================================
// Screen Capture Wrappers (DXGI Desktop Duplication + GDI Fallback)
// ============================================================================
struct FastScreenSnapshot {
    int width = 0, height = 0;
    std::vector<uint8_t> bgra;

    bool captureWindow(DxgiDesktopCapturer& dxgi, bool& useDxgi, HDC screenDC, const RECT& winRect) {
        width  = static_cast<int>(winRect.right - winRect.left);
        height = static_cast<int>(winRect.bottom - winRect.top);
        if (width <= 0 || height <= 0) return false;

        if (useDxgi) {
            ScreenRect sr{static_cast<int>(winRect.left), static_cast<int>(winRect.top), width, height};
            if (dxgi.captureRectBGRA(sr, bgra, 250)) return true;
            if (dxgi.isHdrUnsupported()) useDxgi = false;
        }

        HDC memDC = CreateCompatibleDC(screenDC);
        HBITMAP memBM = CreateCompatibleBitmap(screenDC, width, height);
        HGDIOBJ oldObj = SelectObject(memDC, memBM);
        BitBlt(memDC, 0, 0, width, height, screenDC, winRect.left, winRect.top, SRCCOPY);

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        bgra.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        GetDIBits(memDC, memBM, 0, height, bgra.data(), &bmi, DIB_RGB_COLORS);

        SelectObject(memDC, oldObj);
        DeleteObject(memBM);
        DeleteDC(memDC);
        return true;
    }

    COLORREF getPixel(int x, int y) const {
        if (x < 0 || x >= width || y < 0 || y >= height) return 0;
        const size_t idx = (static_cast<size_t>(y) * width + x) * 4;
        return RGB(bgra[idx + 2], bgra[idx + 1], bgra[idx + 0]);
    }
};

struct StripView {
    const uint8_t* data = nullptr;
    int w = 0, h = 0, stride = 0;
};

struct LiveFrameReader {
    DxgiDesktopCapturer dxgi;
    std::array<Win32StripCapturer, DxgiDesktopCapturer::MAX_STRIPS> gdiStrips;
    std::array<int, DxgiDesktopCapturer::MAX_STRIPS> gdiW{0, 0};
    std::array<int, DxgiDesktopCapturer::MAX_STRIPS> gdiH{0, 0};
    bool useDxgi = true;

    bool readFrame(
        HDC screenDC,
        const ScreenPoint* probes, int probeCount, COLORREF* outProbes,
        const bool* wantStrip, const ScreenRect* strips, int stripCount,
        StripView* outStrips, bool* outFrameUpdated = nullptr)
    {
        for (int s = 0; s < stripCount; ++s) outStrips[s] = {};
        if (outFrameUpdated) *outFrameUpdated = true;

        if (useDxgi) {
            if (dxgi.captureProbesAndStrips(probes, probeCount, outProbes, wantStrip, strips, stripCount, 0, outFrameUpdated)) {
                for (int s = 0; s < stripCount; ++s) {
                    if (wantStrip && wantStrip[s]) {
                        outStrips[s] = {dxgi.stripData(s), dxgi.stripWidth(s), dxgi.stripHeight(s), dxgi.stripStride(s)};
                    }
                }
                return true;
            }
            if (dxgi.isHdrUnsupported()) useDxgi = false;
        }

        for (int i = 0; i < probeCount; ++i) {
            outProbes[i] = GetPixel(screenDC, probes[i].x, probes[i].y);
        }
        for (int s = 0; s < stripCount; ++s) {
            if (!wantStrip || !wantStrip[s] || strips[s].w <= 0 || strips[s].h <= 0) continue;
            if (gdiW[s] != strips[s].w || gdiH[s] != strips[s].h) {
                if (!gdiStrips[s].init(strips[s].w, strips[s].h)) continue;
                gdiW[s] = strips[s].w;
                gdiH[s] = strips[s].h;
            }
            if (gdiStrips[s].capture(strips[s].x, strips[s].y)) {
                outStrips[s] = {gdiStrips[s].data(), gdiStrips[s].width(), gdiStrips[s].height(), gdiStrips[s].stride()};
            }
        }
        return true;
    }

    const char* backendName() const { return useDxgi ? "DXGI" : "GDI"; }
};

// ============================================================================
// HSV Color Matching & Deepest-Interior Pixel Lock Helpers
// ============================================================================
struct HsvColor { float h = 0.0f, s = 0.0f, v = 0.0f; };

inline HsvColor rgbToHsv(COLORREF pixel) {
    float r = GetRValue(pixel) / 255.0f;
    float g = GetGValue(pixel) / 255.0f;
    float b = GetBValue(pixel) / 255.0f;
    float mx = std::max({r, g, b});
    float mn = std::min({r, g, b});
    float df = mx - mn;

    HsvColor out;
    out.v = mx;
    out.s = (mx > 1e-5f) ? (df / mx) : 0.0f;
    if (df <= 1e-5f)  out.h = 0.0f;
    else if (mx == r) out.h = 60.0f * std::fmod(((g - b) / df) + 6.0f, 6.0f);
    else if (mx == g) out.h = 60.0f * (((b - r) / df) + 2.0f);
    else              out.h = 60.0f * (((r - g) / df) + 4.0f);
    return out;
}

inline float hueDistance(float h1, float h2) {
    float d = std::fabs(h1 - h2);
    return (d > 180.0f) ? (360.0f - d) : d;
}

HsvColor samplePatchHsv(const FastScreenSnapshot& snap, int cx, int cy) {
    int sumR = 0, sumG = 0, sumB = 0, cnt = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int x = cx + dx, y = cy + dy;
            if (x >= 0 && x < snap.width && y >= 0 && y < snap.height) {
                COLORREF p = snap.getPixel(x, y);
                sumR += GetRValue(p); sumG += GetGValue(p); sumB += GetBValue(p);
                ++cnt;
            }
        }
    }
    return (cnt > 0) ? rgbToHsv(RGB(sumR / cnt, sumG / cnt, sumB / cnt))
                     : rgbToHsv(snap.getPixel(cx, cy));
}

bool isRunnerColorMatch(COLORREF pixel) {
    HsvColor c = rgbToHsv(pixel);
    return (c.h >= 178.0f && c.h <= 222.0f && c.s >= 0.42f && c.v >= 0.35f);
}

bool isTaggerColorMatch(COLORREF pixel) {
    HsvColor c = rgbToHsv(pixel);
    return ((c.h <= 22.0f || c.h >= 338.0f) && c.s >= 0.48f && c.v >= 0.38f);
}

bool isMenuCartHsvCalib(COLORREF pixel) {
    HsvColor c = rgbToHsv(pixel);
    return (c.h >= 205.0f && c.h <= 250.0f && c.s >= 0.40f && c.v >= 0.42f);
}

bool isMenuCartProbeMatch(COLORREF pixel, const CalibrationConfig& cfg) {
    HsvColor c = rgbToHsv(pixel);
    return (hueDistance(c.h, cfg.menuHue) <= MENU_HUE_TOL && c.s >= 0.36f && c.v >= 0.36f);
}

template <typename Pred>
bool findDeepestMatch(
    const FastScreenSnapshot& snap,
    int x0, int y0, int x1, int y1,
    Pred pred, int minRadius,
    int& outX, int& outY, int& outClearance)
{
    x0 = std::max(0, x0); y0 = std::max(0, y0);
    x1 = std::min(snap.width, x1); y1 = std::min(snap.height, y1);
    int rw = x1 - x0, rh = y1 - y0;
    if (rw <= 0 || rh <= 0) return false;

    std::vector<int> dist(static_cast<size_t>(rw) * rh, 0);
    for (int y = 0; y < rh; ++y) {
        for (int x = 0; x < rw; ++x) {
            if (!pred(x, y, snap.getPixel(x0 + x, y0 + y))) {
                dist[static_cast<size_t>(y) * rw + x] = 0;
            } else if (x == 0 || y == 0) {
                dist[static_cast<size_t>(y) * rw + x] = 1;
            } else {
                dist[static_cast<size_t>(y) * rw + x] =
                    std::min(dist[static_cast<size_t>(y - 1) * rw + x],
                             dist[static_cast<size_t>(y) * rw + (x - 1)]) + 1;
            }
        }
    }

    int bestD = 0, bestX = -1, bestY = -1;
    for (int y = rh - 1; y >= 0; --y) {
        for (int x = rw - 1; x >= 0; --x) {
            int& d = dist[static_cast<size_t>(y) * rw + x];
            if (d == 0) continue;
            if (x == rw - 1 || y == rh - 1) d = 1;
            else d = std::min(d, std::min(dist[static_cast<size_t>(y + 1) * rw + x],
                                          dist[static_cast<size_t>(y) * rw + (x + 1)]) + 1);
            if (d > bestD) { bestD = d; bestX = x0 + x; bestY = y0 + y; }
        }
    }

    if (bestD >= minRadius && bestX >= 0) {
        outX = bestX; outY = bestY; outClearance = bestD;
        return true;
    }
    return false;
}

// ============================================================================
// Window Discovery, Calibration & Multi-Round Session Lifecycle
// ============================================================================
static void enableDpiAwareness() {
    HMODULE user32 = GetModuleHandleA("user32.dll");
    if (user32) {
        using SetDpiCtxFn = BOOL(WINAPI*)(void*);
        auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(reinterpret_cast<void*>(static_cast<intptr_t>(-4)))) return;
    }
    SetProcessDPIAware();
}

BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam) {
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;
    char windowTitle[256] = {0}, className[256] = {0};
    GetWindowTextA(hwnd, windowTitle, sizeof(windowTitle));
    GetClassNameA(hwnd, className, sizeof(className));

    if (std::string(className) == "WINDOWSCLIENT" || std::string(windowTitle) == "Roblox") {
        RECT rect{};
        GetWindowRect(hwnd, &rect);
        if ((rect.right - rect.left) > 300 && (rect.bottom - rect.top) > 300) {
            *reinterpret_cast<HWND*>(lParam) = hwnd;
            return FALSE;
        }
    }
    return TRUE;
}

HWND findRobloxWindow() {
    HWND hwnd = NULL;
    EnumWindows(EnumWindowsProc, reinterpret_cast<LPARAM>(&hwnd));
    return hwnd;
}

bool calibrateSpeedometerFromSnapshot(
    const FastScreenSnapshot& snap, SpeedometerScanner& speedScanner, CalibrationConfig& cfg)
{
    if (snap.width <= 0 || snap.height <= 0 || snap.bgra.empty()) return false;
    int roiW = std::min(snap.width,  std::max(160, static_cast<int>(snap.width  * 0.30)));
    int roiH = std::min(snap.height, std::max(120, static_cast<int>(snap.height * 0.28)));
    int roiY = snap.height - roiH;

    const uint8_t* roiPtr = snap.bgra.data() + static_cast<size_t>(roiY) * snap.width * 4;
    CalibrationResult cal = speedScanner.calibrateFromZero(roiPtr, roiW, roiH, snap.width * 4, 0, roiY);
    if (cal.ok) {
        cfg.speedOriginX = cal.originX;
        cfg.speedOriginY = cal.originY;
        cfg.speedDigitH  = cal.digitH;
        return true;
    }
    return false;
}

struct ToastMsg {
    std::string text;
    std::chrono::steady_clock::time_point until{};
    void set(const std::string& t, int durationMs = 3800) {
        text = t;
        until = std::chrono::steady_clock::now() + std::chrono::milliseconds(durationMs);
    }
    bool active() const {
        return !text.empty() && std::chrono::steady_clock::now() < until;
    }
};

void runAutoCalibration(
    HWND robloxHwnd, HDC screenDC, LiveFrameReader& reader,
    FavorOverlay& overlay, SummaryOverlay& summaryOverlay,
    SpeedometerScanner& speedScanner, ClassicBannerScanner& bannerScanner,
    CalibrationConfig& cfg, CalibState& calibState, std::vector<POINT>& initialRolePixels,
    ToastMsg& toast)
{
    if (!robloxHwnd || GetForegroundWindow() != robloxHwnd) {
        toast.set("click inside Roblox first, then press [" + vkToKeyName(cfg.hotkeys[HK_CALIB]) + "]");
        return;
    }

    overlay.hide();
    summaryOverlay.hide(true);

    RECT winRect{};
    FastScreenSnapshot snap;
    if (!GetWindowRect(robloxHwnd, &winRect) || !snap.captureWindow(reader.dxgi, reader.useDxgi, screenDC, winRect)) {
        toast.set("failed to capture Roblox window");
        return;
    }

    const int width = snap.width, height = snap.height;

    BannerCalibResult bcal = bannerScanner.calibrateFromSnapshot(snap.bgra.data(), width, height, width * 4);
    if (bcal.ok) {
        cfg.bannerX = bcal.x;
        cfg.bannerY = bcal.y;
        cfg.bannerH = bcal.tmplH;
    }

    int menuClear = 0;
    bool menuFound = findDeepestMatch(
        snap, 0, static_cast<int>(height * 0.20),
        static_cast<int>(width * 0.18), static_cast<int>(height * 0.80),
        [](int, int, COLORREF px) { return isMenuCartHsvCalib(px); },
        3, cfg.pauseX, cfg.pauseY, menuClear);
    if (menuFound) {
        cfg.menuHue = samplePatchHsv(snap, cfg.pauseX, cfg.pauseY).h;
    } else {
        cfg.pauseX = -1; cfg.pauseY = -1;
    }

    bool speedFound = calibrateSpeedometerFromSnapshot(snap, speedScanner, cfg);

    std::vector<POINT> cyanPts, redPts;
    for (int y = static_cast<int>(height * 0.68); y < height; ++y) {
        for (int x = 0; x < width / 3; ++x) {
            COLORREF px = snap.getPixel(x, y);
            if (isRunnerColorMatch(px))      cyanPts.push_back({x, y});
            else if (isTaggerColorMatch(px)) redPts.push_back({x, y});
        }
    }

    if (cyanPts.size() >= redPts.size() && cyanPts.size() > 20) {
        initialRolePixels = std::move(cyanPts);
        calibState = CalibState::WaitForTagger;
    } else if (redPts.size() > 20) {
        initialRolePixels = std::move(redPts);
        calibState = CalibState::WaitForRunner;
    } else {
        calibState = CalibState::Idle;
        toast.set("calibrated (role not found in bottom-left)");
        if (bcal.ok || menuFound || speedFound) cfg.save();
    }
}

void pollRoleOverlap(
    HWND robloxHwnd, HDC screenDC, LiveFrameReader& reader,
    CalibrationConfig& cfg, CalibState& calibState, const std::vector<POINT>& initialRolePixels,
    ToastMsg& toast)
{
    RECT winRect{};
    FastScreenSnapshot snap;
    if (!GetWindowRect(robloxHwnd, &winRect) || !snap.captureWindow(reader.dxgi, reader.useDxgi, screenDC, winRect)) {
        return;
    }

    std::vector<POINT> overlaps;
    int minX = snap.width, minY = snap.height, maxX = -1, maxY = -1;
    for (const auto& pt : initialRolePixels) {
        COLORREF px = snap.getPixel(pt.x, pt.y);
        if ((calibState == CalibState::WaitForTagger && isTaggerColorMatch(px)) ||
            (calibState == CalibState::WaitForRunner && isRunnerColorMatch(px))) {
            overlaps.push_back(pt);
            minX = std::min(minX, static_cast<int>(pt.x));
            minY = std::min(minY, static_cast<int>(pt.y));
            maxX = std::max(maxX, static_cast<int>(pt.x));
            maxY = std::max(maxY, static_cast<int>(pt.y));
        }
    }

    if (overlaps.size() >= 15 && maxX >= minX && maxY >= minY) {
        int rw = maxX - minX + 1, rh = maxY - minY + 1;
        std::vector<uint8_t> mask(static_cast<size_t>(rw) * rh, 0);
        for (const auto& pt : overlaps) {
            mask[static_cast<size_t>(pt.y - minY) * rw + (pt.x - minX)] = 1;
        }
        int bestX = overlaps[overlaps.size() / 2].x;
        int bestY = overlaps[overlaps.size() / 2].y;
        int roleMargin = 1;
        findDeepestMatch(
            snap, minX, minY, maxX + 1, maxY + 1,
            [&](int lx, int ly, COLORREF) { return mask[static_cast<size_t>(ly) * rw + lx] != 0; },
            1, bestX, bestY, roleMargin);

        cfg.roleX = bestX;
        cfg.roleY = bestY;
        cfg.roleCalibrated = true;
        calibState = CalibState::Idle;
        cfg.save();
        toast.set("calibration saved! ready for match");
    }
}

void finishMatchAndShowSummary(
    SessionState& sess, const CalibrationConfig& cfg,
    FavorOverlay& overlay, SummaryOverlay& summaryOverlay,
    const SpeedometerScanner& speedScanner, const SpeedLimitTracker& speedTracker,
    ToastMsg& toast)
{
    const int violations = speedTracker.violationCount();
    const int64_t penMs  = speedTracker.penaltyMs();
    overlay.startOutro(sess.runnerTime.count(), sess.taggerTime.count(), violations, penMs);

    const bool spdCal = speedScanner.isCalibrated();
    const bool spdVer = sess.isSpeedVerified(spdCal);
    const int  spdStatus = !spdCal ? 0 : (spdVer ? 1 : 2);

    MatchSummaryData data;
    data.runnerMs        = sess.runnerTime.count();
    data.taggerMs        = sess.taggerTime.count();
    data.pauseMs         = sess.midRoundPauseTime.count();
    data.speedCalibrated = spdCal;
    data.speedVerified   = spdVer;
    data.violationCount  = violations;
    data.penaltyMs       = penMs;
    data.speedCap        = SPEED_CAP;
    data.roundsPlayed    = sess.roundsPlayed;
    data.shotKeyLabel    = vkToLowerKeyName(cfg.hotkeys[HK_SHOT]);
    data.copyKeyLabel    = vkToLowerKeyName(cfg.hotkeys[HK_COPY]);
    data.closeKeyLabel   = vkToLowerKeyName(cfg.hotkeys[HK_PAUSE]);
    data.buildLabel      = currentBuildLabel();
    data.utcStamp        = currentUtcMinuteStamp();
    data.verifyCode      = computeMatchVerifyCode(
        data.buildLabel, data.runnerMs, data.taggerMs, data.pauseMs, data.penaltyMs,
        data.violationCount, data.roundsPlayed, spdStatus, data.utcStamp);
    data.botMatchString  = formatBotMatchString(
        data.buildLabel, data.runnerMs, data.taggerMs, data.pauseMs, data.penaltyMs,
        data.violationCount, data.roundsPlayed, data.utcStamp, data.verifyCode);
    summaryOverlay.show(data);

    sess.clearSession();
    sess.heldAfterEnd = true;
    toast.set("match summary opened - press [" + vkToKeyName(cfg.hotkeys[HK_SHOT]) + "] to screenshot", 4500);
}

void updateOverlays(
    bool robloxActive, bool haveWinRect, CalibState calibState, const RECT& winRect,
    SessionState& sess, bool overlayPausedState, const std::string& customBadge,
    const SpeedLimitTracker& speedTracker,
    FavorOverlay& overlay, SummaryOverlay& summaryOverlay, ToastMsg& toast)
{
    if (!robloxActive || !haveWinRect || calibState != CalibState::Idle) {
        overlay.hide();
        summaryOverlay.hide(false);
        return;
    }

    if (sess.active && sess.inRound) {
        overlay.update(winRect, sess.runnerTime.count(), sess.taggerTime.count(),
                       overlayPausedState, speedTracker.violationCount(), speedTracker.penaltyMs(), customBadge);
    } else if (overlay.isPlayingOutro()) {
        overlay.updateOutro(winRect);
    } else {
        overlay.hide();
    }

    if (summaryOverlay.isActive()) {
        if (summaryOverlay.update(winRect) && sess.heldAfterEnd) {
            sess.heldAfterEnd = false;
            toast.set("armed and waiting for next match");
        }
    } else {
        summaryOverlay.hide(false);
    }
}

struct ScopedHighResTimer {
    ScopedHighResTimer()  { timeBeginPeriod(1); }
    ~ScopedHighResTimer() { timeEndPeriod(1); }
};

int runUtgTimerApp() {
    ScopedHighResTimer hiResTimer;
    enableDpiAwareness();

    CalibrationConfig cfg;
    SessionState sess;
    CalibState calibState = CalibState::Idle;
    std::vector<POINT> initialRolePixels;

    std::array<HotkeyEdge, HK_COUNT> hkEdges{};

    SpeedometerScanner   speedScanner;
    ClassicBannerScanner bannerScanner;
    ClassicClockScanner  clockScanner;
    SpeedLimitTracker    speedTracker;
    speedTracker.speedCap               = SPEED_CAP;
    speedTracker.sustainSeconds         = SPEED_VIOLATION_SEC;
    speedTracker.decelBurstThreshold    = SPEED_BURST_DECEL_UPS;
    speedTracker.decelWindowSeconds     = SPEED_DECEL_WIN_SEC;
    speedTracker.unreadableGraceSeconds = SPEED_UNREADABLE_SEC;
    speedTracker.decayMultiplier        = 2.0f;
    speedTracker.burstDecayMultiplier   = 1.5f;
    speedTracker.penaltyInitialSeconds  = SPEED_PENALTY_INITIAL_SEC;
    speedTracker.penaltyPerSecond       = SPEED_PENALTY_PER_SEC;

    cfg.load(speedScanner, bannerScanner);
    g_sfxEnabled = cfg.sfxEnabled;

    LiveFrameReader reader;
    FavorOverlay    overlay;
    SummaryOverlay  summaryOverlay;
    UtgAppWindow    appWin;
    overlay.init();
    summaryOverlay.init();
    if (!appWin.init()) return 1;

    HWND robloxHwnd = NULL;
    HDC  screenDC   = GetDC(NULL);
    auto lastTick        = Clock::now();
    auto lastCalibPoll   = Clock::now();
    auto lastClockScan   = Clock::now();
    auto lastIdleScan    = Clock::now();
    auto lastInfTextScan = Clock::now();
    bool cachedBannerVisible  = false;
    bool cachedBannerInfinite = false;
    ToastMsg toast;

    while (!appWin.isClosed()) {
        // While the 650ms FIFA startup wipe is playing, defer DXGI/Roblox initialization so the
        // animation plays smoothly from frame 0 to 100% without stalling on D3D11CreateDevice!
        if (appWin.isPlayingIntro()) {
            AppUiSnapshot introUi{};
            introUi.bannerCalibrated = bannerScanner.isCalibrated();
            introUi.speedCalibrated  = speedScanner.isCalibrated();
            introUi.menuCalibrated   = (cfg.pauseX >= 0 && cfg.pauseY >= 0);
            introUi.roleCalibrated   = cfg.roleCalibrated;
            introUi.sfxEnabled       = cfg.sfxEnabled;
            introUi.hotkeys          = cfg.hotkeys;
            appWin.tick(introUi);
            lastTick = Clock::now();
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
            continue;
        }

        overlay.pumpMessages();
        summaryOverlay.pumpMessages();

        const bool suppressHotkeys = appWin.isCapturingInput();

        if (hkEdges[HK_LOCK].triggered(cfg.hotkeys[HK_LOCK], suppressHotkeys)) {
            robloxHwnd = GetForegroundWindow();
            toast.set("locked onto active window");
            lastTick = Clock::now();
        }

        if (hkEdges[HK_PAUSE].triggered(cfg.hotkeys[HK_PAUSE], suppressHotkeys)) {
            if (sess.active) {
                sess.manualPaused = !sess.manualPaused;
            } else if (sess.heldAfterEnd) {
                sess.heldAfterEnd = false;
                lastIdleScan = Clock::now();
                summaryOverlay.dismiss();
            } else if (summaryOverlay.isActive()) {
                summaryOverlay.dismiss();
            }
        }

        if (hkEdges[HK_END].triggered(cfg.hotkeys[HK_END], suppressHotkeys) && sess.active) {
            finishMatchAndShowSummary(sess, cfg, overlay, summaryOverlay, speedScanner, speedTracker, toast);
        }

        if (hkEdges[HK_RESET].triggered(cfg.hotkeys[HK_RESET], suppressHotkeys) && sess.active) {
            overlay.hide();
            sess.clearSession();
            speedTracker.reset();
            toast.set("session reset");
        }

        auto doScreenshot = [&]() {
            std::string savedFile;
            bool copiedClip = false;
            if (summaryOverlay.saveScreenshot(savedFile, copiedClip)) {
                toast.set("saved " + savedFile + (copiedClip ? " + copied to clipboard" : ""), 4500);
            } else {
                toast.set("end a match first to screenshot results");
            }
        };

        if (hkEdges[HK_SHOT].triggered(cfg.hotkeys[HK_SHOT], suppressHotkeys)) doScreenshot();

        if (hkEdges[HK_COPY].triggered(cfg.hotkeys[HK_COPY], suppressHotkeys)) {
            if (summaryOverlay.copyBotString()) {
                toast.set("copied bot string to clipboard", 3500);
            } else {
                toast.set("end a match first to copy bot string");
            }
        }

        bool robloxValid = (robloxHwnd != NULL && IsWindow(robloxHwnd) && IsWindowVisible(robloxHwnd) && !IsIconic(robloxHwnd));
        if (!robloxValid) {
            overlay.hide();
            summaryOverlay.hide(false);
            robloxHwnd = findRobloxWindow();
            if (robloxHwnd != NULL) {
                RECT rc{};
                if (GetWindowRect(robloxHwnd, &rc)) {
                    reader.useDxgi = reader.dxgi.ensureMonitor((rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2);
                }
                robloxValid = true;
            }
        }

        if (hkEdges[HK_CALIB].triggered(cfg.hotkeys[HK_CALIB], suppressHotkeys)) {
            runAutoCalibration(robloxHwnd, screenDC, reader, overlay, summaryOverlay,
                               speedScanner, bannerScanner, cfg, calibState, initialRolePixels, toast);
            lastTick = Clock::now();
        }

        const auto now = Clock::now();
        const bool robloxActive = robloxValid && (GetForegroundWindow() == robloxHwnd);

        if (calibState != CalibState::Idle && robloxActive &&
            std::chrono::duration_cast<std::chrono::milliseconds>(now - lastCalibPoll).count() >= 150) {
            lastCalibPoll = now;
            pollRoleOverlap(robloxHwnd, screenDC, reader, cfg, calibState, initialRolePixels, toast);
        }

        const auto delta = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTick);
        const float dtSec = delta.count() / 1000.0f;
        lastTick = now;

        bool overlayPausedState = false;
        std::string customBadge;
        RECT winRect{};
        const bool haveWinRect = robloxValid && (GetWindowRect(robloxHwnd, &winRect) != FALSE);
        const int winW = static_cast<int>(winRect.right - winRect.left);
        const int winH = static_cast<int>(winRect.bottom - winRect.top);

        if (sess.active) {
            if (sess.manualPaused) {
                overlayPausedState = true;
                if (sess.isRoundLive()) sess.midRoundPauseTime += delta;
                else                    sess.downtimeTime += delta;
                sess.endBufferTime = std::chrono::milliseconds(0);
            } else if (!robloxActive) {
                if (sess.isRoundLive()) sess.midRoundPauseTime += delta;
                else                    sess.downtimeTime += delta;
                sess.endBufferTime = std::chrono::milliseconds(0);
            } else if (haveWinRect && winW > 200 && winH > 120) {
                const bool menuEnabled = (cfg.pauseX >= 0 && cfg.pauseY >= 0);
                ScreenPoint probes[2] = {
                    {static_cast<int>(winRect.left) + cfg.roleX, static_cast<int>(winRect.top) + cfg.roleY},
                    {static_cast<int>(winRect.left) + (menuEnabled ? cfg.pauseX : 0),
                     static_cast<int>(winRect.top)  + (menuEnabled ? cfg.pauseY : 0)}
                };
                COLORREF cols[2] = {};

                int bx = 0, by = 0, bw = 0, bh = 0;
                ClassicBannerScanner::computeBannerStrip(winW, winH, bx, by, bw, bh);

                const bool wantSpeed = sess.inRound && speedScanner.isCalibrated();
                bool wantStrips[2] = {wantSpeed, true};
                ScreenRect strips[2] = {{}, {static_cast<int>(winRect.left) + bx, static_cast<int>(winRect.top) + by, bw, bh}};
                if (wantSpeed) {
                    const auto& cal = speedScanner.calibration();
                    strips[0] = {static_cast<int>(winRect.left) + cal.stripX,
                                 static_cast<int>(winRect.top)  + cal.stripY,
                                 cal.stripW, cal.stripH};
                }

                if (!sess.inRound) {
                    // Between-round downtime: throttle banner scan to 100ms (~10 Hz) to save CPU!
                    sess.downtimeTime += delta;
                    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastIdleScan).count() >= 100) {
                        lastIdleScan = now;
                        bool wantOnlyBanner[2] = {false, true};
                        StripView views[2];
                        reader.readFrame(screenDC, nullptr, 0, nullptr, wantOnlyBanner, strips, 2, views);
                        if (bannerScanner.isClassicVisible(views[1].data, views[1].w, views[1].h, views[1].stride, bx, by, winH)) {
                            bool isInf = bannerScanner.isInfiniteClassicBanner(views[1].data, views[1].w, views[1].h, views[1].stride, bx, by, winW);
                            cachedBannerVisible  = true;
                            cachedBannerInfinite = isInf;
                            if (sess.resumeNextRound(!isInf)) {
                                speedTracker.reset();
                                toast.set(!isInf ? "switched to classic - timer reset" : "switched to infinite classic - timer reset", 2800);
                            }
                            overlay.startIntro();
                        }
                    }
                } else {
                    StripView views[2];
                    bool frameUpdated = true;
                    reader.readFrame(screenDC, probes, 2, cols, wantStrips, strips, 2, views, &frameUpdated);

                    if (frameUpdated) {
                        cachedBannerVisible = bannerScanner.isClassicVisible(views[1].data, views[1].w, views[1].h, views[1].stride, bx, by, winH);
                        if (cachedBannerVisible) {
                            if (bannerScanner.isInfiniteClassicPosition(winW)) {
                                cachedBannerInfinite = true;
                            } else if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastInfTextScan).count() >= 160) {
                                lastInfTextScan = now;
                                cachedBannerInfinite = bannerScanner.isInfinitePrefixVisible(
                                    views[1].data, views[1].w, views[1].h, views[1].stride, bx, by);
                            }
                        } else {
                            cachedBannerInfinite = false;
                        }
                    }

                    const bool bannerVisible = cachedBannerVisible;
                    const bool bannerIsTimed = bannerVisible && !cachedBannerInfinite;
                    const bool isRunner      = isRunnerColorMatch(cols[0]);
                    const bool isMenuClosed  = !menuEnabled || isMenuCartProbeMatch(cols[1], cfg);
                    sess.lastRoleWasRunner   = isRunner;

                    if (bannerVisible && frameUpdated) {
                        ModeSwitchEvent modeEv = sess.onBannerModeObserved(bannerIsTimed);
                        if (modeEv == ModeSwitchEvent::SwitchedToTimedReset) {
                            speedTracker.reset();
                            toast.set("switched to classic - timer reset", 2800);
                        } else if (modeEv == ModeSwitchEvent::SwitchedToInfiniteReset) {
                            speedTracker.reset();
                            toast.set("switched to infinite classic - timer reset", 2800);
                        }
                    }

                    // Countdown clock is ONLY polled in Timed Classic to detect the 275s start gate.
                    if (bannerVisible && sess.isTimedClassic && frameUpdated && views[1].data) {
                        const int clockPollMs = sess.roundTouchedStart ? 250 : 80;
                        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastClockScan).count() >= clockPollMs) {
                            lastClockScan = now;
                            ClockReading ck = clockScanner.readClock(
                                views[1].data, views[1].w, views[1].h, views[1].stride,
                                bx, by, bannerScanner.lastX(), bannerScanner.lastY(), bannerScanner.templateHeight());
                            if (sess.onTimedClockPoll(ck.isTimed, ck.seconds) == ModeSwitchEvent::TouchedStart) {
                                toast.set("round " + std::to_string(sess.roundsPlayed) + " / " + std::to_string(LB_CLASSIC_MAX_ROUNDS) + " live!", 2500);
                            }
                        }
                    }

                    const bool preStartLocked = sess.isPreStartLocked();
                    if (preStartLocked) {
                        customBadge = (sess.lastClockSec > TIMED_LOCKOUT_START_SEC)
                            ? ("START @ " + std::to_string(TIMED_LOCKOUT_START_SEC))
                            : ("WAIT " + std::to_string(TIMED_LOCKOUT_START_SEC) + "s");
                    }

                    if (bannerVisible || !isMenuClosed) {
                        if (!isMenuClosed) {
                            overlayPausedState = true;
                            if (sess.isRoundLive()) sess.midRoundPauseTime += delta;
                            else                    sess.downtimeTime += delta;
                        } else if (preStartLocked) {
                            sess.downtimeTime += delta;
                        } else {
                            if (isRunner) sess.runnerTime += delta;
                            else          sess.taggerTime += delta;

                            if (wantSpeed && views[0].data) {
                                SpeedReading sr{sess.lastValidSpeed, 1.0f, 1};
                                if (frameUpdated) {
                                    const auto& cal = speedScanner.calibration();
                                    sr = speedScanner.readSpeed(views[0].data, views[0].w, views[0].h, views[0].stride, cal.stripX, cal.stripY);
                                    ++sess.speedTotalFrames;
                                    if (sr.speed >= 0) {
                                        ++sess.speedValidFrames;
                                        sess.lastValidSpeed = sr.speed;
                                    }
                                }
                                if (speedTracker.update(dtSec, sr)) {
                                    playViolationSound();
                                    toast.set("speed violation #" + std::to_string(speedTracker.violationCount()) + " (>40 sustained) -30s!");
                                }
                            }
                        }
                        sess.endBufferTime = std::chrono::milliseconds(0);
                    } else {
                        sess.endBufferTime += delta;
                        if (sess.endBufferTime.count() >= ROUND_END_BUFFER_MS) {
                            RoundEndAction actEnd = sess.onRoundBannerEnded();
                            if (actEnd == RoundEndAction::AutoEndMatch) {
                                finishMatchAndShowSummary(sess, cfg, overlay, summaryOverlay, speedScanner, speedTracker, toast);
                            } else {
                                overlay.hide();
                                if (actEnd == RoundEndAction::CancelToIdle) {
                                    speedTracker.reset();
                                    toast.set("pre-275s round ignored - armed & ready");
                                }
                            }
                        }
                    }
                }
            }
        } else if (!sess.heldAfterEnd && !summaryOverlay.isWiping() && !overlay.isAnimating() &&
                   robloxActive && haveWinRect && winW > 200 && winH > 120 && calibState == CalibState::Idle &&
                   std::chrono::duration_cast<std::chrono::milliseconds>(now - lastIdleScan).count() >= 100) {
            lastIdleScan = now;
            int bx = 0, by = 0, bw = 0, bh = 0;
            ClassicBannerScanner::computeBannerStrip(winW, winH, bx, by, bw, bh);
            bool wantStrips[2] = {false, true};
            ScreenRect strips[2] = {{}, {static_cast<int>(winRect.left) + bx, static_cast<int>(winRect.top) + by, bw, bh}};
            StripView views[2];

            reader.readFrame(screenDC, nullptr, 0, nullptr, wantStrips, strips, 2, views);
            if (bannerScanner.isClassicVisible(views[1].data, views[1].w, views[1].h, views[1].stride, bx, by, winH)) {
                bool isInf = bannerScanner.isInfiniteClassicBanner(views[1].data, views[1].w, views[1].h, views[1].stride, bx, by, winW);
                cachedBannerVisible  = true;
                cachedBannerInfinite = isInf;
                sess.startNewSession(!isInf);
                speedTracker.reset();
                if (summaryOverlay.isActive()) summaryOverlay.dismiss();
                overlay.startIntro();
            }
        }

        updateOverlays(robloxActive, haveWinRect, calibState, winRect,
                       sess, overlayPausedState, customBadge, speedTracker,
                       overlay, summaryOverlay, toast);

        AppUiSnapshot ui{};
        ui.robloxLocked      = robloxValid;
        ui.captureBackend    = reader.backendName();
        ui.bannerCalibrated  = bannerScanner.isCalibrated();
        ui.speedCalibrated   = speedScanner.isCalibrated();
        ui.menuCalibrated    = (cfg.pauseX >= 0 && cfg.pauseY >= 0);
        ui.roleCalibrated    = cfg.roleCalibrated && (calibState == CalibState::Idle);
        ui.waitingRoleSwitch = (calibState != CalibState::Idle);
        ui.sessionActive     = sess.active;
        ui.inRound           = sess.inRound;
        ui.roundLive         = sess.isRoundLive();
        ui.isTimedClassic    = sess.isTimedClassic;
        ui.inPreStartLockout = sess.isPreStartLocked();
        ui.isPaused          = sess.manualPaused || overlayPausedState || (sess.active && !robloxActive);
        ui.isRunner          = sess.lastRoleWasRunner;
        ui.runnerSec         = sess.runnerTime.count() / 1000.0;
        ui.taggerSec         = sess.taggerTime.count() / 1000.0;
        ui.penaltySec        = speedTracker.penaltySeconds();
        ui.violations        = speedTracker.violationCount();
        ui.currentSpeed      = sess.lastValidSpeed;
        ui.clockSeconds      = sess.lastClockSec;
        ui.roundsPlayed      = sess.roundsPlayed;
        ui.sfxEnabled        = cfg.sfxEnabled;
        ui.hotkeys           = cfg.hotkeys;

        if (!robloxValid) {
            ui.statusBanner = "waiting for roblox";
            ui.statusDetail = "launch Roblox UTG - auto-locks as soon as window appears";
        } else if (calibState != CalibState::Idle) {
            ui.statusBanner = "calibrating role...";
            ui.statusDetail = (calibState == CalibState::WaitForTagger)
                ? "switch to TAGGER in Roblox to finish overlap lock"
                : "switch to RUNNER in Roblox to finish overlap lock";
        } else if (sess.active) {
            if (!sess.inRound) {
                ui.statusBanner = "between rounds";
                ui.statusDetail = "timer held across maps - resumes on next round or [" + vkToKeyName(cfg.hotkeys[HK_END]) + "] to finish";
            } else if (sess.isPreStartLocked()) {
                ui.statusBanner = (sess.lastClockSec > TIMED_LOCKOUT_START_SEC) ? "start @ 275s!" : "waiting for 275s";
                ui.statusDetail = (sess.lastClockSec >= 0)
                    ? ("timer held (" + std::to_string(sess.lastClockSec) + "s) - round counts once clock hits 275s")
                    : "timer held - round counts once clock hits 275s";
            } else if (ui.isPaused) {
                ui.statusBanner = "session paused";
                ui.statusDetail = sess.manualPaused
                    ? ("press [" + vkToKeyName(cfg.hotkeys[HK_PAUSE]) + "] to resume")
                    : (!robloxActive ? "tabbed out of Roblox" : "in-game menu open");
            } else {
                ui.statusBanner = sess.lastRoleWasRunner ? "live: runner" : "live: tagger";
                ui.statusDetail = sess.isTimedClassic
                    ? ("round " + std::to_string(sess.roundsPlayed) + " / 2 active - auto-ends after round 2")
                    : ("infinite classic active - summary opens when match ends");
            }
        } else if (sess.heldAfterEnd) {
            ui.statusBanner = "match finished";
            ui.statusDetail = "press [" + vkToKeyName(cfg.hotkeys[HK_SHOT]) + "] to screenshot, or [" + vkToKeyName(cfg.hotkeys[HK_PAUSE]) + "] / [X] to arm";
        } else {
            ui.statusBanner = "armed & ready";
            ui.statusDetail = "start a classic or infinite classic round to track automatically";
        }

        if (toast.active()) {
            ui.statusDetail = toast.text;
        }

        AppActions act = appWin.tick(ui);
        if (act.requestCalibrate) {
            toast.set("click inside Roblox and press [" + vkToKeyName(cfg.hotkeys[HK_CALIB]) + "] at 0 speed facing green wall");
        }
        if (act.requestScreenshot) doScreenshot();
        if (act.requestEndMatch) {
            if (sess.active) {
                finishMatchAndShowSummary(sess, cfg, overlay, summaryOverlay, speedScanner, speedTracker, toast);
            } else {
                toast.set("no active session to end");
            }
        }
        if (act.requestResetSession) {
            overlay.hide();
            sess.clearSession();
            speedTracker.reset();
            toast.set("session reset");
        }
        if (act.requestToggleSfx) {
            cfg.sfxEnabled = !cfg.sfxEnabled;
            g_sfxEnabled = cfg.sfxEnabled;
            cfg.save();
        }
        if (act.reboundSlot >= 0 && act.reboundSlot < HK_COUNT && act.reboundVk > 0) {
            cfg.hotkeys[act.reboundSlot] = act.reboundVk;
            cfg.save();
            toast.set("rebound hotkey to [" + vkToKeyName(act.reboundVk) + "]");
        }

        const bool anyWipeActive = overlay.isAnimating() || summaryOverlay.isWiping();
        int sleepMs = anyWipeActive
            ? 8
            : ((robloxActive && sess.active && sess.inRound) ? 16 : (appWin.isFocused() ? 20 : 33));
        std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
    }

    ReleaseDC(NULL, screenDC);
    return 0;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return runUtgTimerApp();
}

int main() {
    return runUtgTimerApp();
}
