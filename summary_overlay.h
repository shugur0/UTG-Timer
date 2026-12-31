#pragma once
// UTG Browser-Style Post-Match Summary Overlay ("utg://match-summary").
// Features:
//   - 100% opaque UTG browser chrome (utg://settings / utg://shop style) with animated sliding
//     light-gray diagonal background stripes behind the stat cards.
//   - Loads Roblox's native ComicNeue-Angular-Bold.ttf privately via AddFontResourceExA(FR_PRIVATE)
//     (filesystem-only scan; never touches Roblox's process) so text matches the exact UTG shop
//     skin font, falling back cleanly to Comic Sans MS if not found.
//   - Authentic UTG team-banner hero ("victory / you won!" with crown on Runner Blue diagonal bands,
//     "defeat / you lost" on Tagger Red bands, or "tie game" on UTG Gold) + golden match-time pill.
//   - Embedded C+D Slant Bevel favor bar with white connector + speedometer font diff (+X.Xs / -X.Xs).
//   - Speed cap violation counter ("0 violations", "1 violation", "2 violations", ...).
//   - FIFA/Premier League 3-block right-to-left staggered slanted broadcast wipe on summon & dismiss.
// Zero external dependencies (standard user32 + gdi32 only). Click-through & focus-safe.

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "overlay_common.h"
#include "summary_sounds.h"

#ifndef FR_PRIVATE
#define FR_PRIVATE 0x10
#endif

namespace utg_speed {

struct MatchSummaryData {
    int64_t runnerMs = 0;
    int64_t taggerMs = 0;
    int64_t pauseMs = 0;
    bool    speedCalibrated = false;
    bool    speedVerified = true;
    int     violationCount = 0;
    int64_t penaltyMs = 0;
    int     speedCap = 40;
    int     roundsPlayed = 0;
    std::string shotKeyLabel = "f6";
    std::string copyKeyLabel = "f7";
    std::string closeKeyLabel = "f1";
    std::string buildLabel = "local build";
    std::string utcStamp;
    std::string verifyCode;
    std::string botMatchString;
};

class SummaryOverlay {
public:
    static constexpr int OVERLAY_W = 480;
    static constexpr int OVERLAY_H = 418;

    static constexpr float INTRO_DURATION_SEC = 0.65f;
    static constexpr float OUTRO_DURATION_SEC = 0.54f;

    // Close [X] and [copy] button local rects inside the 480x418 overlay
    static constexpr int CLOSE_X0 = 442;
    static constexpr int CLOSE_Y0 = 8;
    static constexpr int CLOSE_X1 = 470;
    static constexpr int CLOSE_Y1 = 34;
    static constexpr int COPY_X0  = 364;
    static constexpr int COPY_Y0  = 8;
    static constexpr int COPY_X1  = 436;
    static constexpr int COPY_Y1  = 34;

    ~SummaryOverlay() { destroy(); }

    bool init() {
        if (hwnd_) return true;

        hwnd_ = createClickThroughOverlayWindow("UTG_SummaryOverlay_WndClass", "UTG Match Summary", OVERLAY_W, OVERLAY_H);
        if (!hwnd_) return false;

        if (!createTopDownDibPair(OVERLAY_W, OVERLAY_H,
                                  memDC_, dib_, oldBmp_, pixels_,
                                  textDC_, textDib_, oldTextBmp_, textPixels_)) {
            destroy();
            return false;
        }

        const char* face = sharedUtgFontFace().c_str();

        fontTab_     = CreateFontA(-14, 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontUrl_     = CreateFontA(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontHero_    = CreateFontA(-28, 0, 0, 0, FW_BOLD,   TRUE,  FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontEyebrow_ = CreateFontA(-13, 0, 0, 0, FW_BOLD,   TRUE,  FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontSub_     = CreateFontA(-14, 0, 0, 0, FW_BOLD,   TRUE,  FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontRow_     = CreateFontA(-16, 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontPill_    = CreateFontA(-14, 0, 0, 0, FW_BOLD,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontTime_    = CreateFontA(-14, 0, 0, 0, FW_BOLD,   TRUE,  FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        fontFoot_    = CreateFontA(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);

        fgPixels_.assign(static_cast<size_t>(OVERLAY_W) * OVERLAY_H * 4, 0);
        winMask_.assign(static_cast<size_t>(OVERLAY_W) * OVERLAY_H, 0);
        contentMask_.assign(static_cast<size_t>(OVERLAY_W) * OVERLAY_H, 0);
        return true;
    }

    void pumpMessages() { pumpOverlayMessages(hwnd_); }

    bool isActive() const { return active_; }
    bool isWiping() const { return active_ && animMode_ != AnimMode::None; }

    // Saves the fully rendered match summary card to a timestamped PNG AND copies it to the clipboard.
    // Works while the summary is open (or right after closing) without needing to tab out of Roblox.
    bool saveScreenshot(std::string& outFilename, bool& outCopiedClipboard) {
        outFilename.clear();
        outCopiedClipboard = false;
        if (!hasSummary_ || fgPixels_.empty()) return false;

        std::vector<uint8_t> snap(static_cast<size_t>(OVERLAY_W) * OVERLAY_H * 4, 0);
        for (int y = 0; y < OVERLAY_H; ++y) {
            const uint8_t* fgRow = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            uint8_t* dstRow = snap.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            for (int x = 0; x < OVERLAY_W; ++x) {
                if (contentMask_[static_cast<size_t>(y) * OVERLAY_W + x] == 0) {
                    std::memcpy(dstRow + x * 4, fgRow + x * 4, 4);
                } else {
                    uint8_t r, g, b, a;
                    sampleAnimatedCardPixel(x, y, 0.0f, r, g, b, a);
                    setPremul(dstRow + x * 4, r, g, b, a);
                }
            }
        }

        std::time_t now = std::time(nullptr);
        std::tm localTm{};
#ifdef _MSC_VER
        localtime_s(&localTm, &now);
#else
        std::tm* ptm = std::localtime(&now);
        if (ptm) localTm = *ptm;
#endif
        char fname[64];
        std::snprintf(fname, sizeof(fname), "utg_match_%04d%02d%02d_%02d%02d%02d.png",
                      localTm.tm_year + 1900, localTm.tm_mon + 1, localTm.tm_mday,
                      localTm.tm_hour, localTm.tm_min, localTm.tm_sec);
        outFilename = fname;

        bool saved = savePremulBgraAsPng(outFilename, snap.data(), OVERLAY_W, OVERLAY_H);
        outCopiedClipboard = copyPremulBgraToClipboard(snap.data(), OVERLAY_W, OVERLAY_H);
        return saved || outCopiedClipboard;
    }

    // Copies the verified UTG3 bot match string to the Windows clipboard and shows "copied!" feedback.
    bool copyBotString() {
        if (!hasSummary_ || data_.botMatchString.empty()) return false;
        if (!copyTextToClipboard(data_.botMatchString)) return false;
        copiedFeedbackActive_ = true;
        copiedFeedbackUntil_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(1600);
        redrawCopyButtonOnFg(copyHovered_, true);
        forceRedraw_ = true;
        playUiTabSound();
        return true;
    }

    void show(const MatchSummaryData& data) {
        if (!hwnd_) return;
        data_ = data;
        closeHovered_ = false;
        copyHovered_ = false;
        copiedFeedbackActive_ = false;
        prevLButton_ = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        buildForegroundLayer(false);
        hasSummary_ = true;
        active_ = true;
        animMode_ = AnimMode::Intro;
        auto now = std::chrono::steady_clock::now();
        animStart_ = now;
        stripeStart_ = now;
        lastStripeFrame_ = std::chrono::steady_clock::time_point{};
        forceRedraw_ = true;
        playSummaryOpenSound();
    }

    void dismiss() {
        if (!active_) return;
        if (animMode_ == AnimMode::Outro) return;
        if (!visible_) {
            active_ = false;
            animMode_ = AnimMode::None;
            return;
        }
        animMode_ = AnimMode::Outro;
        animStart_ = std::chrono::steady_clock::now();
        forceRedraw_ = true;
        playSummaryCloseSound();
    }

    void hide(bool clearActive = false) {
        if (clearActive) {
            active_ = false;
            animMode_ = AnimMode::None;
        }
        if (hwnd_ && visible_) {
            ShowWindow(hwnd_, SW_HIDE);
            visible_ = false;
        }
    }

    // Call every tick while robloxActive && isActive().
    // Returns true on the exact tick the user clicks the red [X] close button.
    bool update(const RECT& gameRect) {
        if (!hwnd_ || !active_) {
            hide(false);
            return false;
        }

        int winW = static_cast<int>(gameRect.right - gameRect.left);
        int winH = static_cast<int>(gameRect.bottom - gameRect.top);
        if (winW < OVERLAY_W + 24 || winH < OVERLAY_H + 24) {
            hide(false);
            return false;
        }

        int x = static_cast<int>(gameRect.left) + (winW - OVERLAY_W) / 2;
        int y = static_cast<int>(gameRect.top)  + (winH - OVERLAY_H) / 2;

        // Hover & click detection on [X] and [copy] buttons + on-top cursor tracking (zero focus steal!)
        bool clickedClose = false;
        bool hoveredNow = false;
        bool copyHoveredNow = false;
        bool cursorMoved = false;
        auto now = std::chrono::steady_clock::now();
        if (visible_ && animMode_ != AnimMode::Outro) {
            POINT pt{};
            if (GetCursorPos(&pt)) {
                int lx = static_cast<int>(pt.x) - x;
                int ly = static_cast<int>(pt.y) - y;
                bool overCard = (lx >= 0 && lx < OVERLAY_W && ly >= 0 && ly < OVERLAY_H);
                cursorMoved = (overCard != cursorOverCard_) || (overCard && (lx != cursorX_ || ly != cursorY_));
                cursorOverCard_ = overCard;
                cursorX_ = lx;
                cursorY_ = ly;
                hoveredNow     = (lx >= CLOSE_X0 && lx <= CLOSE_X1 && ly >= CLOSE_Y0 && ly <= CLOSE_Y1);
                copyHoveredNow = (lx >= COPY_X0  && lx <= COPY_X1  && ly >= COPY_Y0  && ly <= COPY_Y1);
            }
            bool lDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (lDown && !prevLButton_) {
                if (hoveredNow) {
                    clickedClose = true;
                    dismiss();
                } else if (copyHoveredNow) {
                    copyBotString();
                }
            }
            prevLButton_ = lDown;
        }

        if (copiedFeedbackActive_ && now >= copiedFeedbackUntil_) {
            copiedFeedbackActive_ = false;
            redrawCopyButtonOnFg(copyHoveredNow, false);
            forceRedraw_ = true;
        }

        if (hoveredNow != closeHovered_ && animMode_ == AnimMode::None) {
            closeHovered_ = hoveredNow;
            redrawCloseButtonOnFg(closeHovered_);
            forceRedraw_ = true;
        }
        if (copyHoveredNow != copyHovered_ && animMode_ == AnimMode::None) {
            copyHovered_ = copyHoveredNow;
            redrawCopyButtonOnFg(copyHovered_, copiedFeedbackActive_);
            forceRedraw_ = true;
        }

        float animElapsed = 0.0f;
        if (animMode_ != AnimMode::None) {
            animElapsed = std::chrono::duration<float>(now - animStart_).count();
            if (animMode_ == AnimMode::Intro && animElapsed >= INTRO_DURATION_SEC) {
                animMode_ = AnimMode::None;
                forceRedraw_ = true;
            } else if (animMode_ == AnimMode::Outro && animElapsed >= OUTRO_DURATION_SEC) {
                hide(true);
                return clickedClose;
            }
        }

        float stripeElapsed = std::chrono::duration<float>(now - stripeStart_).count();
        bool isWiping = (animMode_ != AnimMode::None);
        auto sinceLastMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastStripeFrame_).count();
        // Smooth ~30 FPS stripe animation while open, capped ~60 FPS during broadcast wipe (avoids DWM queue stalls)
        bool wipeTick   = isWiping && (sinceLastMs >= 14);
        bool stripeTick = !isWiping && (sinceLastMs >= 32);
        bool moved = (x != lastX_ || y != lastY_);

        if (!visible_ || forceRedraw_ || wipeTick || stripeTick || cursorMoved) {
            composeFrame(animMode_, animElapsed, stripeElapsed);
            presentLayered(x, y);
            forceRedraw_ = false;
            lastStripeFrame_ = now;
            lastX_ = x;
            lastY_ = y;
        } else if (moved) {
            SetWindowPos(hwnd_, HWND_TOPMOST, x, y, OVERLAY_W, OVERLAY_H,
                         SWP_NOACTIVATE | SWP_NOSIZE | SWP_SHOWWINDOW);
            lastX_ = x;
            lastY_ = y;
        }

        if (!visible_) {
            ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
            SetWindowPos(hwnd_, HWND_TOPMOST, x, y, OVERLAY_W, OVERLAY_H,
                         SWP_NOACTIVATE | SWP_NOSIZE | SWP_SHOWWINDOW);
            visible_ = true;
        }

        return clickedClose;
    }

private:
    enum class AnimMode { None, Intro, Outro };

    HWND hwnd_ = nullptr;
    HDC memDC_ = nullptr;
    HDC textDC_ = nullptr;
    HBITMAP dib_ = nullptr;
    HBITMAP textDib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    HGDIOBJ oldTextBmp_ = nullptr;

    HFONT fontTab_     = nullptr;
    HFONT fontUrl_     = nullptr;
    HFONT fontHero_    = nullptr;
    HFONT fontEyebrow_ = nullptr;
    HFONT fontSub_     = nullptr;
    HFONT fontRow_     = nullptr;
    HFONT fontPill_    = nullptr;
    HFONT fontTime_    = nullptr;
    HFONT fontFoot_    = nullptr;

    uint8_t* pixels_ = nullptr;
    uint8_t* textPixels_ = nullptr;
    std::vector<uint8_t> fgPixels_;    // Static foreground layer (chrome + cards + text + border; transparent in content bg)
    std::vector<uint8_t> winMask_;     // Full rounded window silhouette [0..255]
    std::vector<uint8_t> contentMask_; // Rounded content area (y >= 71) where sliding gray stripes appear [0..255]

    MatchSummaryData data_{};
    bool hasSummary_ = false;
    bool active_ = false;
    bool visible_ = false;
    bool forceRedraw_ = true;
    bool closeHovered_ = false;
    bool copyHovered_ = false;
    bool copiedFeedbackActive_ = false;
    std::chrono::steady_clock::time_point copiedFeedbackUntil_{};
    bool cursorOverCard_ = false;
    int  cursorX_ = -1, cursorY_ = -1;
    bool prevLButton_ = false;
    int lastX_ = -99999, lastY_ = -99999;

    AnimMode animMode_ = AnimMode::None;
    std::chrono::steady_clock::time_point animStart_{};
    std::chrono::steady_clock::time_point stripeStart_{};
    std::chrono::steady_clock::time_point lastStripeFrame_{};

    // --- Anti-aliased Vector Primitives onto fgPixels_ ---

    void fillRectAA(float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        int ix0 = std::max(0, static_cast<int>(std::floor(x0)));
        int iy0 = std::max(0, static_cast<int>(std::floor(y0)));
        int ix1 = std::min(OVERLAY_W, static_cast<int>(std::ceil(x1)));
        int iy1 = std::min(OVERLAY_H, static_cast<int>(std::ceil(y1)));
        for (int y = iy0; y < iy1; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            for (int x = ix0; x < ix1; ++x) {
                blendPremul(row + x * 4, r, g, b, a);
            }
        }
    }

    void drawRoundRect(float x0, float y0, float x1, float y1, float rad,
                       bool doFill, uint8_t fR, uint8_t fG, uint8_t fB, uint8_t fA,
                       float borderW, uint8_t bR, uint8_t bG, uint8_t bB, uint8_t bA)
    {
        drawRoundRectBuf(fgPixels_.data(), OVERLAY_W, OVERLAY_H,
                         x0, y0, x1, y1, rad, doFill, fR, fG, fB, fA,
                         borderW, bR, bG, bB, bA);
    }

    void drawGradientPill(float x0, float y0, float x1, float y1, float rad,
                          uint8_t topR, uint8_t topG, uint8_t topB,
                          uint8_t botR, uint8_t botG, uint8_t botB,
                          float borderW, uint8_t bR, uint8_t bG, uint8_t bB)
    {
        float cx = 0.5f * (x0 + x1);
        float cy = 0.5f * (y0 + y1);
        float hx = 0.5f * (x1 - x0);
        float hy = 0.5f * (y1 - y0);
        int ix0 = std::max(0, static_cast<int>(std::floor(x0 - 2.0f)));
        int iy0 = std::max(0, static_cast<int>(std::floor(y0 - 2.0f)));
        int ix1 = std::min(OVERLAY_W, static_cast<int>(std::ceil(x1 + 2.0f)));
        int iy1 = std::min(OVERLAY_H, static_cast<int>(std::ceil(y1 + 2.0f)));

        for (int y = iy0; y < iy1; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            float py = y + 0.5f;
            float t = std::clamp((py - y0) / (y1 - y0), 0.0f, 1.0f);
            uint8_t fr = clampByte(topR * (1.0f - t) + botR * t);
            uint8_t fg = clampByte(topG * (1.0f - t) + botG * t);
            uint8_t fb = clampByte(topB * (1.0f - t) + botB * t);
            for (int x = ix0; x < ix1; ++x) {
                float px = x + 0.5f;
                float d = sdRoundRect(px, py, cx, cy, hx, hy, rad);
                float outCov = std::clamp(0.7f - d, 0.0f, 1.0f);
                if (outCov <= 0.0f) continue;
                float inCov = std::clamp(0.7f - (d + borderW), 0.0f, 1.0f);
                if (inCov > 0.0f) blendPremul(row + x * 4, fr, fg, fb, clampByte(inCov * 255.0f));
                float bCov = std::clamp(outCov - inCov, 0.0f, 1.0f);
                if (bCov > 0.0f) blendPremul(row + x * 4, bR, bG, bB, clampByte(bCov * 255.0f));
            }
        }
    }

    void drawLineAA(float ax, float ay, float bx, float by, float halfWidth,
                    uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255)
    {
        int ix0 = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - halfWidth - 2.0f)));
        int iy0 = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - halfWidth - 2.0f)));
        int ix1 = std::min(OVERLAY_W, static_cast<int>(std::ceil(std::max(ax, bx) + halfWidth + 2.0f)));
        int iy1 = std::min(OVERLAY_H, static_cast<int>(std::ceil(std::max(ay, by) + halfWidth + 2.0f)));
        for (int y = iy0; y < iy1; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            float py = y + 0.5f;
            for (int x = ix0; x < ix1; ++x) {
                float px = x + 0.5f;
                float d = sdSegment(px, py, ax, ay, bx, by);
                float cov = std::clamp(halfWidth + 0.55f - d, 0.0f, 1.0f);
                if (cov > 0.0f) blendPremul(row + x * 4, r, g, b, clampByte(cov * a));
            }
        }
    }

    void drawCircleAA(float cx, float cy, float rad, bool doFill,
                      uint8_t fR, uint8_t fG, uint8_t fB,
                      float borderW, uint8_t bR, uint8_t bG, uint8_t bB)
    {
        int ix0 = std::max(0, static_cast<int>(std::floor(cx - rad - 2.0f)));
        int iy0 = std::max(0, static_cast<int>(std::floor(cy - rad - 2.0f)));
        int ix1 = std::min(OVERLAY_W, static_cast<int>(std::ceil(cx + rad + 2.0f)));
        int iy1 = std::min(OVERLAY_H, static_cast<int>(std::ceil(cy + rad + 2.0f)));
        for (int y = iy0; y < iy1; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            float py = y + 0.5f;
            for (int x = ix0; x < ix1; ++x) {
                float px = x + 0.5f;
                float d = std::hypot(px - cx, py - cy) - rad;
                float outCov = std::clamp(0.7f - d, 0.0f, 1.0f);
                if (outCov <= 0.0f) continue;
                float inCov = std::clamp(0.7f - (d + borderW), 0.0f, 1.0f);
                if (doFill && inCov > 0.0f) blendPremul(row + x * 4, fR, fG, fB, clampByte(inCov * 255.0f));
                float bCov = std::clamp(outCov - inCov, 0.0f, 1.0f);
                if (bCov > 0.0f) blendPremul(row + x * 4, bR, bG, bB, clampByte(bCov * 255.0f));
            }
        }
    }

    // Draw UTG gold victory crown emblem (polygon fill + crisp 2px black outline)
    void drawUtgCrown(float ox, float oy) {
        struct Pt { float x, y; };
        const Pt pts[7] = {
            {ox +  2.0f, oy + 19.0f},
            {ox +  0.0f, oy +  5.0f},
            {ox +  7.5f, oy + 11.5f},
            {ox + 13.0f, oy +  1.0f},
            {ox + 18.5f, oy + 11.5f},
            {ox + 26.0f, oy +  5.0f},
            {ox + 24.0f, oy + 19.0f}
        };

        int ix0 = std::max(0, static_cast<int>(std::floor(ox - 3.0f)));
        int iy0 = std::max(0, static_cast<int>(std::floor(oy - 3.0f)));
        int ix1 = std::min(OVERLAY_W, static_cast<int>(std::ceil(ox + 29.0f)));
        int iy1 = std::min(OVERLAY_H, static_cast<int>(std::ceil(oy + 23.0f)));

        for (int y = iy0; y < iy1; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            float py = y + 0.5f;
            for (int x = ix0; x < ix1; ++x) {
                float px = x + 0.5f;
                // Point-in-polygon + distance to edges for crisp AA fill and 1.8px black outline
                bool inside = false;
                float minDist = 1e9f;
                for (int i = 0, j = 6; i < 7; j = i++) {
                    float d = sdSegment(px, py, pts[j].x, pts[j].y, pts[i].x, pts[i].y);
                    if (d < minDist) minDist = d;
                    bool cond = ((pts[i].y > py) != (pts[j].y > py)) &&
                                (px < (pts[j].x - pts[i].x) * (py - pts[i].y) / (pts[j].y - pts[i].y + 1e-6f) + pts[i].x);
                    if (cond) inside = !inside;
                }
                if (inside) {
                    float t = std::clamp((py - oy) / 19.0f, 0.0f, 1.0f);
                    uint8_t cr = clampByte(255.0f - t * 12.0f);
                    uint8_t cg = clampByte(232.0f - t * 44.0f);
                    uint8_t cb = clampByte(112.0f - t * 56.0f);
                    blendPremul(row + x * 4, cr, cg, cb, 255);
                }
                float bCov = std::clamp(1.65f - minDist, 0.0f, 1.0f);
                if (bCov > 0.0f) {
                    blendPremul(row + x * 4, 18, 18, 22, clampByte(bCov * 255.0f));
                }
            }
        }
    }

    void drawGdiTextOnFg(const std::string& text, HFONT font, RECT rc, UINT alignFlags,
                         uint8_t r, uint8_t g, uint8_t b, int outlineRad = 0, bool dropShadow = false)
    {
        if (text.empty() || !textDC_ || !textPixels_ || !font) return;

        int pad = outlineRad + (dropShadow ? 3 : 2);
        int x0 = std::max(0, static_cast<int>(rc.left) - pad);
        int x1 = std::min(OVERLAY_W, static_cast<int>(rc.right) + pad + 4);
        int y0 = std::max(0, static_cast<int>(rc.top) - pad);
        int y1 = std::min(OVERLAY_H, static_cast<int>(rc.bottom) + pad + 2);

        for (int y = y0; y < y1; ++y) {
            std::memset(textPixels_ + (static_cast<size_t>(y) * OVERLAY_W + x0) * 4,
                        0, static_cast<size_t>(x1 - x0) * 4);
        }

        HGDIOBJ prevFont = SelectObject(textDC_, font);
        SetBkMode(textDC_, TRANSPARENT);
        SetTextColor(textDC_, RGB(255, 255, 255));
        DrawTextA(textDC_, text.c_str(), -1, &rc, alignFlags | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        SelectObject(textDC_, prevFont);

        if (dropShadow) {
            for (int y = y0; y < y1; ++y) {
                int sy = y - 2;
                if (sy < y0) continue;
                const uint8_t* srcRow = textPixels_ + static_cast<size_t>(sy) * OVERLAY_W * 4;
                uint8_t* dstRow = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
                for (int x = x0 + 2; x < x1; ++x) {
                    uint8_t cov = srcRow[(x - 2) * 4 + 2];
                    if (cov > 0) blendPremul(dstRow + x * 4, 12, 14, 18, clampByte(cov * 0.45f));
                }
            }
        }

        if (outlineRad > 0) {
            int r2 = outlineRad * outlineRad + 1;
            for (int y = y0; y < y1; ++y) {
                uint8_t* dstRow = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
                for (int x = x0; x < x1; ++x) {
                    uint8_t maxCov = 0;
                    for (int dy = -outlineRad; dy <= outlineRad; ++dy) {
                        int sy = y + dy;
                        if (sy < y0 || sy >= y1) continue;
                        const uint8_t* srow = textPixels_ + static_cast<size_t>(sy) * OVERLAY_W * 4;
                        for (int dx = -outlineRad; dx <= outlineRad; ++dx) {
                            if (dx * dx + dy * dy > r2) continue;
                            int sx = x + dx;
                            if (sx < x0 || sx >= x1) continue;
                            if (srow[sx * 4 + 2] > maxCov) maxCov = srow[sx * 4 + 2];
                        }
                    }
                    if (maxCov > 0) blendPremul(dstRow + x * 4, 16, 16, 20, maxCov);
                }
            }
        }

        for (int y = y0; y < y1; ++y) {
            const uint8_t* srcRow = textPixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
            uint8_t* dstRow = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            for (int x = x0; x < x1; ++x) {
                uint8_t cov = srcRow[x * 4 + 2];
                if (cov > 0) blendPremul(dstRow + x * 4, r, g, b, cov);
            }
        }
    }

    int measureTextWidth(const std::string& text, HFONT font) {
        if (!textDC_ || !font || text.empty()) return 60;
        HGDIOBJ prev = SelectObject(textDC_, font);
        RECT rc{0, 0, 0, 0};
        DrawTextA(textDC_, text.c_str(), -1, &rc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(textDC_, prev);
        return static_cast<int>(rc.right - rc.left);
    }

    void drawUtgDiffOnFg(const std::string& text, int topY, uint8_t fillR, uint8_t fillG, uint8_t fillB) {
        drawUtgDiffText(fgPixels_.data(), OVERLAY_W, OVERLAY_H, text, topY, 0, 5,
                        fillR, fillG, fillB, 14, 16, 20, 2.2f, 1.0f);
    }

    void redrawCloseButtonOnFg(bool hovered) {
        uint8_t g = hovered ? 128 : 102;
        uint8_t b = hovered ? 128 : 102;
        drawRoundRect(444.0f, 10.0f, 468.0f, 32.0f, 5.0f, true, 255, g, b, 255, 2.0f, 22, 22, 22, 255);
        drawLineAA(451.0f, 16.0f, 461.0f, 26.0f, 1.15f, 20, 20, 20);
        drawLineAA(461.0f, 16.0f, 451.0f, 26.0f, 1.15f, 20, 20, 20);
    }

    void redrawCopyButtonOnFg(bool hovered, bool copied) {
        uint8_t r = copied ? 46  : (hovered ? 84  : 59);
        uint8_t g = copied ? 182 : (hovered ? 148 : 128);
        uint8_t b = copied ? 106 : (hovered ? 252 : 246);
        drawRoundRect(366.0f, 10.0f, 436.0f, 32.0f, 5.0f, true, r, g, b, 255, 2.0f, 22, 22, 22, 255);
        drawGdiTextOnFg(copied ? "copied!" : "copy bot", fontFoot_, RECT{368, 11, 434, 31}, DT_CENTER, 255, 255, 255, 1);
    }

    static std::string fmtSec(double sec) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1fs", sec);
        return std::string(buf);
    }

    static std::string fmtMatchClock(double totalSec) {
        int s = std::max(0, static_cast<int>(std::lround(totalSec)));
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
        return std::string(buf);
    }

    // Builds all static foreground elements onto fgPixels_ while leaving the white content backdrop
    // (y >= 71) transparent so animated sliding diagonal stripes render seamlessly behind the cards.
    void buildForegroundLayer(bool closeHover) {
        std::fill(fgPixels_.begin(), fgPixels_.end(), 0);
        std::fill(winMask_.begin(), winMask_.end(), 0);
        std::fill(contentMask_.begin(), contentMask_.end(), 0);

        constexpr float wx0 = 4.0f, wy0 = 4.0f, wx1 = OVERLAY_W - 4.0f, wy1 = OVERLAY_H - 4.0f;
        constexpr float wCx = 0.5f * (wx0 + wx1), wCy = 0.5f * (wy0 + wy1);
        constexpr float wHx = 0.5f * (wx1 - wx0), wHy = 0.5f * (wy1 - wy0);
        constexpr float wRad = 10.0f;

        // 1. Window silhouette masks, soft outer shadow, and opaque top browser chrome (y < 71)
        for (int y = 0; y < OVERLAY_H; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            uint8_t* wRow = winMask_.data() + static_cast<size_t>(y) * OVERLAY_W;
            uint8_t* cRow = contentMask_.data() + static_cast<size_t>(y) * OVERLAY_W;
            float py = y + 0.5f;
            for (int x = 0; x < OVERLAY_W; ++x) {
                float px = x + 0.5f;

                float dWin = sdRoundRect(px, py, wCx, wCy, wHx, wHy, wRad);
                float wCov = std::clamp(0.7f - dWin, 0.0f, 1.0f);
                wRow[x] = clampByte(wCov * 255.0f);

                // Drop shadow only outside the opaque window interior
                if (wCov < 1.0f) {
                    float dSh = sdRoundRect(px, py, wCx + 1.5f, wCy + 2.5f, wHx + 0.5f, wHy + 0.5f, wRad + 1.0f);
                    if (dSh < 3.0f) {
                        float st = std::clamp((3.0f - dSh) / 3.5f, 0.0f, 1.0f);
                        blendPremul(row + x * 4, 0, 0, 0, clampByte(st * st * 68.0f));
                    }
                }

                if (wCov <= 0.0f) continue;

                if (py < wy0 + 30.0f) {
                    blendPremul(row + x * 4, 224, 224, 224, clampByte(wCov * 255.0f));
                } else if (py < wy0 + 66.0f) {
                    blendPremul(row + x * 4, 236, 236, 236, clampByte(wCov * 255.0f));
                } else {
                    // Mark content region so composeFrame fills opaque #FDFDFD + sliding stripes here
                    cRow[x] = wRow[x];
                }
            }
        }

        // 2. Browser Tabs (utg://settings style)
        drawRoundRect(14.0f, 9.0f, 152.0f, 38.0f, 6.0f, true, 236, 236, 236, 255, 2.0f, 22, 22, 22, 255);
        fillRectAA(16.0f, 32.0f, 150.0f, 39.0f, 236, 236, 236, 255);
        drawCircleAA(28.0f, 21.0f, 5.0f, true, 59, 126, 246, 1.8f, 22, 22, 22);
        drawGdiTextOnFg("summary", fontTab_, RECT{38, 12, 130, 31}, DT_LEFT, 20, 20, 22);
        drawLineAA(135.0f, 17.5f, 142.0f, 24.5f, 1.0f, 40, 40, 42);
        drawLineAA(142.0f, 17.5f, 135.0f, 24.5f, 1.0f, 40, 40, 42);

        drawRoundRect(158.0f, 11.0f, 264.0f, 34.0f, 6.0f, true, 214, 214, 214, 255, 1.8f, 70, 70, 74, 255);
        drawGdiTextOnFg("utg timer", fontTab_, RECT{168, 13, 244, 31}, DT_LEFT, 108, 108, 112);
        drawLineAA(248.0f, 18.5f, 254.0f, 24.5f, 0.9f, 120, 120, 124);
        drawLineAA(254.0f, 18.5f, 248.0f, 24.5f, 0.9f, 120, 120, 124);

        drawRoundRect(270.0f, 11.0f, 294.0f, 34.0f, 6.0f, true, 226, 226, 226, 255, 1.8f, 70, 70, 74, 255);
        drawLineAA(278.0f, 22.5f, 286.0f, 22.5f, 1.0f, 65, 65, 70);
        drawLineAA(282.0f, 18.5f, 282.0f, 26.5f, 1.0f, 65, 65, 70);

        drawLineAA(402.0f, 22.0f, 414.0f, 22.0f, 1.1f, 25, 25, 28);
        drawRoundRect(423.0f, 16.0f, 435.0f, 27.0f, 1.5f, false, 0, 0, 0, 0, 1.8f, 25, 25, 28, 255);
        redrawCloseButtonOnFg(closeHover);
        redrawCopyButtonOnFg(false, false);

        fillRectAA(wx0 + 2.0f, 32.0f, 14.0f, 34.0f, 22, 22, 22, 255);
        fillRectAA(152.0f, 32.0f, wx1 - 2.0f, 34.0f, 22, 22, 22, 255);

        // 3. Address Toolbar + Golden UTG Match-Time Pill (matching UTG's "2,137" coin pill!)
        drawRoundRect(14.0f, 39.0f, 38.0f, 63.0f, 5.0f, true, 248, 248, 248, 255, 1.8f, 22, 22, 22, 255);
        drawLineAA(28.5f, 46.5f, 23.0f, 51.0f, 1.0f, 25, 25, 28);
        drawLineAA(23.0f, 51.0f, 28.5f, 55.5f, 1.0f, 25, 25, 28);

        drawRoundRect(42.0f, 39.0f, 66.0f, 63.0f, 5.0f, true, 238, 238, 238, 255, 1.8f, 95, 95, 98, 255);
        drawLineAA(51.5f, 46.5f, 57.0f, 51.0f, 1.0f, 135, 135, 138);
        drawLineAA(57.0f, 51.0f, 51.5f, 55.5f, 1.0f, 135, 135, 138);

        drawRoundRect(72.0f, 39.0f, 382.0f, 63.0f, 6.0f, true, 248, 248, 248, 255, 1.8f, 22, 22, 22, 255);
        drawCircleAA(85.0f, 50.0f, 4.5f, false, 0, 0, 0, 1.6f, 40, 40, 44);
        drawLineAA(88.5f, 53.5f, 92.5f, 57.5f, 1.0f, 40, 40, 44);
        drawGdiTextOnFg("utg://match-summary", fontUrl_, RECT{99, 40, 232, 62}, DT_LEFT, 32, 32, 36);
        {
            std::string stamp = data_.buildLabel;
            if (!data_.verifyCode.empty()) stamp += " | " + data_.verifyCode;
            bool isRelease = (data_.buildLabel.rfind("release", 0) == 0);
            uint8_t sR = isRelease ? 28 : 178;
            uint8_t sG = isRelease ? 116 : 102;
            uint8_t sB = isRelease ? 74 : 20;
            drawGdiTextOnFg(stamp, fontFoot_, RECT{220, 40, 376, 62}, DT_RIGHT, sR, sG, sB);
        }

        double runSec = data_.runnerMs / 1000.0;
        double tagSec = data_.taggerMs / 1000.0;
        double pauseSec = data_.pauseMs / 1000.0;
        double penaltySec = data_.penaltyMs / 1000.0;
        double totalActive = runSec + tagSec; // Real match duration for the top-right golden clock pill
        double effTagSec = tagSec + penaltySec;
        double effTotal = runSec + effTagSec;
        float ratio = (effTotal > 0.0)
            ? std::clamp(static_cast<float>(runSec / effTotal), 0.0f, 1.0f)
            : 0.5f;
        int runPct = (effTotal > 0.0) ? static_cast<int>(std::lround(ratio * 100.0f)) : 50;
        int tagPct = 100 - runPct;
        int diffTenths = static_cast<int>(std::llround((runSec - effTagSec) * 10.0));

        drawGradientPill(388.0f, 39.0f, 468.0f, 63.0f, 6.0f, 252, 218, 129, 211, 155, 46, 1.8f, 22, 22, 22);
        drawCircleAA(401.0f, 51.0f, 6.2f, true, 255, 232, 128, 1.6f, 145, 96, 16);
        drawLineAA(401.0f, 51.0f, 401.0f, 47.5f, 0.85f, 145, 96, 16);
        drawLineAA(401.0f, 51.0f, 404.2f, 52.2f, 0.85f, 145, 96, 16);
        drawGdiTextOnFg(fmtMatchClock(totalActive), fontTime_, RECT{410, 40, 464, 62}, DT_CENTER, 255, 255, 255, 1);

        fillRectAA(wx0 + 2.0f, 69.0f, wx1 - 2.0f, 71.0f, 22, 22, 22, 255);

        // 4. Authentic UTG Shop / Team-Banner Result Header (y = 80..132, 100% opaque!)
        int64_t netDiffMs = data_.runnerMs - data_.taggerMs - data_.penaltyMs;
        bool isWin  = (netDiffMs > 0);
        bool isLoss = (netDiffMs < 0);

        constexpr float bx0 = 24.0f, by0 = 80.0f, bx1 = OVERLAY_W - 24.0f, by1 = 132.0f;
        constexpr float bCx = 0.5f * (bx0 + bx1), bCy = 0.5f * (by0 + by1);
        constexpr float bHx = 0.5f * (bx1 - bx0), bHy = 0.5f * (by1 - by0);
        constexpr float bRad = 7.0f;

        // Crisp offset drop shadow behind banner
        drawRoundRect(bx0 + 2.0f, by0 + 3.0f, bx1 + 2.0f, by1 + 3.0f, bRad, true, 18, 20, 26, 75, 0.0f, 0, 0, 0, 0);

        float c1[3], c2[3], c3[3];
        std::string eyebrowTxt, heroTxt;
        uint8_t subR, subG, subB;

        if (isWin) {
            c1[0] = 59.0f;  c1[1] = 126.0f; c1[2] = 246.0f;
            c2[0] = 118.0f; c2[1] = 166.0f; c2[2] = 248.0f;
            c3[0] = 210.0f; c3[1] = 224.0f; c3[2] = 250.0f;
            eyebrowTxt = "victory";
            heroTxt    = "you won!";
            subR = 34; subG = 82; subB = 186;
        } else if (isLoss) {
            c1[0] = 242.0f; c1[1] = 56.0f;  c1[2] = 62.0f;
            c2[0] = 247.0f; c2[1] = 124.0f; c2[2] = 126.0f;
            c3[0] = 250.0f; c3[1] = 206.0f; c3[2] = 206.0f;
            eyebrowTxt = "defeat";
            heroTxt    = "you lost";
            subR = 176; subG = 32; subB = 38;
        } else {
            c1[0] = 235.0f; c1[1] = 178.0f; c1[2] = 42.0f;
            c2[0] = 245.0f; c2[1] = 210.0f; c2[2] = 112.0f;
            c3[0] = 252.0f; c3[1] = 238.0f; c3[2] = 194.0f;
            eyebrowTxt = "even match";
            heroTxt    = "tie game";
            subR = 132; subG = 94; subB = 18;
        }

        for (int y = static_cast<int>(by0) - 1; y <= static_cast<int>(by1) + 1; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            float py = y + 0.5f;
            float v = std::clamp((py - by0) / (by1 - by0), 0.0f, 1.0f);
            float topHi = (py < by0 + 4.0f) ? 28.0f : 0.0f;
            float botSh = std::clamp((v - 0.84f) / 0.16f, 0.0f, 1.0f) * 26.0f;
            for (int x = static_cast<int>(bx0) - 1; x <= static_cast<int>(bx1) + 1; ++x) {
                float px = x + 0.5f;
                float d = sdRoundRect(px, py, bCx, bCy, bHx, bHy, bRad);
                float outCov = std::clamp(0.7f - d, 0.0f, 1.0f);
                if (outCov <= 0.0f) continue;
                float inCov = std::clamp(0.7f - (d + 2.0f), 0.0f, 1.0f);
                float bCov  = std::clamp(outCov - inCov, 0.0f, 1.0f);

                if (inCov > 0.0f) {
                    float uBan = (px - bx0) - (py - by0) * 0.65f;
                    float tMid   = std::clamp((uBan - 240.0f) + 0.5f, 0.0f, 1.0f);
                    float tRight = std::clamp((uBan - 282.0f) + 0.5f, 0.0f, 1.0f);
                    float r = std::clamp(c1[0] * (1.0f - tMid) + c2[0] * (tMid - tRight) + c3[0] * tRight + topHi - botSh, 0.0f, 255.0f);
                    float g = std::clamp(c1[1] * (1.0f - tMid) + c2[1] * (tMid - tRight) + c3[1] * tRight + topHi - botSh, 0.0f, 255.0f);
                    float b = std::clamp(c1[2] * (1.0f - tMid) + c2[2] * (tMid - tRight) + c3[2] * tRight + topHi - botSh, 0.0f, 255.0f);
                    blendPremul(row + x * 4, clampByte(r), clampByte(g), clampByte(b), clampByte(inCov * 255.0f));
                }
                if (bCov > 0.0f) {
                    blendPremul(row + x * 4, 20, 20, 24, clampByte(bCov * 255.0f));
                }
            }
        }

        int txHero = static_cast<int>(bx0) + 18;
        if (isWin) {
            drawUtgCrown(bx0 + 16.0f, by0 + 16.0f);
            txHero = static_cast<int>(bx0) + 52;
        }
        drawGdiTextOnFg(eyebrowTxt, fontEyebrow_, RECT{txHero + 2, 82, 280, 99}, DT_LEFT, 255, 255, 255, 1);
        drawGdiTextOnFg(heroTxt, fontHero_, RECT{txHero, 95, 290, 128}, DT_LEFT, 255, 255, 255, 2, true);

        std::string rightTag = (data_.roundsPlayed > 1)
            ? (std::to_string(data_.roundsPlayed) + " rounds classic")
            : "1v1 classic";
        drawGdiTextOnFg(rightTag, fontSub_, RECT{310, 82, static_cast<int>(bx1) - 14, 130}, DT_RIGHT, subR, subG, subB);

        // 5. Final C+D Slant Bevel Favor Card (y = 142..210)
        drawRoundRect(24.0f, 142.0f, OVERLAY_W - 24.0f, 210.0f, 5.0f, true, 255, 255, 255, 255, 1.8f, 142, 145, 152, 255);
        fillRectAA(26.0f, 205.0f, OVERLAY_W - 26.0f, 208.0f, 220, 222, 226, 255);

        constexpr float barL = 44.0f, barR = OVERLAY_W - 44.0f;
        constexpr float barT = 181.0f, barB = 195.0f;
        constexpr float barW = barR - barL, barH = barB - barT;
        constexpr float barCx = 0.5f * (barL + barR), barCy = 0.5f * (barT + barB);
        constexpr float barHx = 0.5f * barW, barHy = 0.5f * barH;
        constexpr float slant = 0.62f;
        float splitU = barL + ratio * barW;

        for (int y = 177; y < 201; ++y) {
            uint8_t* row = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
            float py = y + 0.5f;
            float v = std::clamp((py - barT) / barH, 0.0f, 1.0f);
            float vDist = (v - 0.28f) / 0.34f;
            float gloss = std::exp(-(vDist * vDist)) * 0.24f - (v * v) * 0.14f;
            float lip = std::clamp(py - (barB - 3.2f), 0.0f, 1.0f);
            float topBevel = (py >= barT) ? std::clamp(2.1f - (py - barT), 0.0f, 1.0f) : 0.0f;

            for (int x = 34; x < OVERLAY_W - 34; ++x) {
                float px = x + 0.5f;
                float pxU = px - (py - barCy) * slant;
                float dFull = sdRoundRect(pxU, py, barCx, barCy, barHx, barHy, 2.6f);
                float cov = std::clamp(0.75f - dFull, 0.0f, 1.0f);
                if (cov <= 0.0f) continue;

                float uL = (px - barL) - (py - barT) * slant;
                float bS1 = smoothBand(uL, 42.0f, 66.0f);
                float bS2 = smoothBand(uL, 73.0f, 84.0f);
                float uR = (barR - px) + (py - barT) * slant;
                float rS1 = smoothBand(uR, 42.0f, 66.0f);
                float rS2 = smoothBand(uR, 73.0f, 84.0f);

                float bR = 59.0f  + gloss * 72.0f + bS1 * 40.0f + bS2 * 78.0f;
                float bG = 128.0f + gloss * 82.0f + bS1 * 32.0f + bS2 * 60.0f;
                float bB = 246.0f + gloss * 35.0f + bS1 * 9.0f  + bS2 * 9.0f;
                float rR = 244.0f + gloss * 35.0f + rS1 * 10.0f + rS2 * 13.0f;
                float rG = 54.0f  + gloss * 68.0f + rS1 * 48.0f + rS2 * 90.0f;
                float rB = 58.0f  + gloss * 68.0f + rS1 * 48.0f + rS2 * 90.0f;

                float sideT = std::clamp(splitU - pxU + 0.5f, 0.0f, 1.0f);
                float fR = std::clamp(bR * sideT + rR * (1.0f - sideT), 0.0f, 255.0f);
                float fG = std::clamp(bG * sideT + rG * (1.0f - sideT), 0.0f, 255.0f);
                float fB = std::clamp(bB * sideT + rB * (1.0f - sideT), 0.0f, 255.0f);

                float deepR = 24.0f * sideT + 162.0f * (1.0f - sideT);
                float deepG = 68.0f * sideT + 20.0f  * (1.0f - sideT);
                float deepB = 182.0f * sideT + 24.0f * (1.0f - sideT);
                fR = std::min(255.0f, fR * (1.0f - lip * 0.68f) + deepR * (lip * 0.68f) + topBevel * 70.0f);
                fG = std::min(255.0f, fG * (1.0f - lip * 0.68f) + deepG * (lip * 0.68f) + topBevel * 70.0f);
                fB = std::min(255.0f, fB * (1.0f - lip * 0.68f) + deepB * (lip * 0.68f) + topBevel * 70.0f);

                if (ratio > 0.015f && ratio < 0.985f) {
                    float connT = std::clamp((2.0f - std::fabs(pxU - splitU)) + 0.6f, 0.0f, 1.0f);
                    if (connT > 0.0f) {
                        fR = fR * (1.0f - connT) + 248.0f * connT;
                        fG = fG * (1.0f - connT) + 250.0f * connT;
                        fB = fB * (1.0f - connT) + 255.0f * connT;
                    }
                }
                blendPremul(row + x * 4, clampByte(fR), clampByte(fG), clampByte(fB), clampByte(cov * 242.0f));
            }
        }

        char dBuf[32];
        int absT = std::abs(diffTenths);
        if (diffTenths > 0)      std::snprintf(dBuf, sizeof(dBuf), "+%d.%ds", absT / 10, absT % 10);
        else if (diffTenths < 0) std::snprintf(dBuf, sizeof(dBuf), "-%d.%ds", absT / 10, absT % 10);
        else                     std::snprintf(dBuf, sizeof(dBuf), "0.0s");

        uint8_t dR = 255, dG = 255, dB = 255;
        if (diffTenths > 0)      { dR = 80;  dG = 198; dB = 255; }
        else if (diffTenths < 0) { dR = 252; dG = 78;  dB = 84;  }
        drawUtgDiffOnFg(dBuf, 147, dR, dG, dB);

        drawGdiTextOnFg("runner " + std::to_string(runPct) + "%", fontTab_, RECT{42, 152, 172, 174}, DT_LEFT,  45, 112, 225);
        drawGdiTextOnFg("tagger " + std::to_string(tagPct) + "%", fontTab_, RECT{OVERLAY_W - 172, 152, OVERLAY_W - 42, 174}, DT_RIGHT, 224, 48, 54);

        // 6. Settings-Style Stat Rows (with violation count!)
        struct StatRow {
            std::string label;
            std::string value;
            uint8_t bgR, bgG, bgB;
            uint8_t fgR, fgG, fgB;
        };
        std::vector<StatRow> rows;
        rows.push_back({"runner time",  fmtSec(runSec),   226, 239, 255,  34,  96, 210});
        rows.push_back({"tagger time",  fmtSec(tagSec),   255, 230, 230, 205,  42,  48});
        int pauseTenths = static_cast<int>(std::llround(pauseSec * 10.0));
        if (pauseTenths > 0) {
            rows.push_back({"mid-round pause", fmtSec(pauseSec), 255, 236, 198, 176,  92,  12});
        } else {
            rows.push_back({"mid-round pause", fmtSec(pauseSec), 232, 234, 238,  50,  52,  58});
        }

        if (data_.speedCalibrated) {
            if (!data_.speedVerified) {
                rows.push_back({"speed cap (>" + std::to_string(data_.speedCap) + ")", "speed unverified", 255, 236, 198, 176, 92, 12});
            } else if (data_.violationCount > 0) {
                std::string vStr = std::to_string(data_.violationCount) + "x";
                if (data_.penaltyMs > 0) {
                    vStr += " (-" + fmtSec(penaltySec) + ")";
                } else {
                    vStr = std::to_string(data_.violationCount) +
                           ((data_.violationCount == 1) ? " violation" : " violations");
                }
                rows.push_back({"speed cap (>" + std::to_string(data_.speedCap) + ")", vStr, 255, 224, 220, 205, 38, 38});
            } else {
                rows.push_back({"speed cap (>" + std::to_string(data_.speedCap) + ")", "0 violations", 224, 246, 232, 26, 138, 68});
            }
        } else {
            rows.push_back({"speed cap (>" + std::to_string(data_.speedCap) + ")", "uncalibrated", 236, 238, 242, 120, 124, 134});
        }

        int ry = 220;
        constexpr int rowH = 36;
        constexpr int rowGap = 7;
        for (const auto& sr : rows) {
            drawRoundRect(24.0f, static_cast<float>(ry), OVERLAY_W - 24.0f, static_cast<float>(ry + rowH),
                          5.0f, true, 255, 255, 255, 255, 1.8f, 145, 148, 154, 255);
            fillRectAA(26.0f, static_cast<float>(ry + rowH - 4), OVERLAY_W - 26.0f, static_cast<float>(ry + rowH - 2),
                       222, 224, 228, 255);

            drawGdiTextOnFg(sr.label, fontRow_, RECT{36, ry + 1, OVERLAY_W - 140, ry + rowH - 3}, DT_LEFT, 24, 24, 28);

            int textW = measureTextWidth(sr.value, fontPill_);
            int pillW = std::max(84, textW + 24);
            int vpX1 = OVERLAY_W - 34;
            int vpX0 = std::max(185, vpX1 - pillW);
            drawRoundRect(static_cast<float>(vpX0), static_cast<float>(ry + 6),
                          static_cast<float>(vpX1), static_cast<float>(ry + rowH - 7),
                          4.0f, true, sr.bgR, sr.bgG, sr.bgB, 255, 1.8f, 45, 48, 54, 255);
            drawGdiTextOnFg(sr.value, fontPill_, RECT{vpX0 + 2, ry + 6, vpX1 - 2, ry + rowH - 7},
                            DT_CENTER, sr.fgR, sr.fgG, sr.fgB);

            ry += rowH + rowGap;
        }

        // 7. Footer Hint
        drawGdiTextOnFg("[" + data_.shotKeyLabel + "] shot  |  [" + data_.copyKeyLabel + "] copy bot  |  [x] / [" + data_.closeKeyLabel + "] close", fontFoot_,
                        RECT{24, OVERLAY_H - 27, OVERLAY_W - 24, OVERLAY_H - 9}, DT_CENTER, 128, 132, 140);

        // 8. Crisp 2px outer solid black browser window frame
        drawRoundRect(wx0, wy0, wx1, wy1, wRad, false, 0, 0, 0, 0, 2.0f, 18, 18, 22, 255);
    }

    // Computes one pixel of the opaque composited browser card (animated sliding light-gray stripes + fgPixels_).
    inline void sampleAnimatedCardPixel(int x, int y, float stripeShift,
                                        uint8_t& outR, uint8_t& outG, uint8_t& outB, uint8_t& outA) const
    {
        const size_t idx = static_cast<size_t>(y) * OVERLAY_W + x;
        const uint8_t* fg = fgPixels_.data() + idx * 4;
        uint8_t cMask = contentMask_[idx];

        // Fast path: outside content area OR fully opaque foreground card/banner/chrome pixel!
        if (cMask == 0 || fg[3] == 255) {
            if (fg[3] == 255) {
                outR = fg[2]; outG = fg[1]; outB = fg[0]; outA = 255;
            } else if (fg[3] > 0) {
                float fa = fg[3] / 255.0f;
                outR = clampByte(fg[2] / fa);
                outG = clampByte(fg[1] / fa);
                outB = clampByte(fg[0] / fa);
                outA = fg[3];
            } else {
                outR = outG = outB = outA = 0;
            }
            return;
        }

        // Compute smooth anti-aliased sliding diagonal stripe (#EEF0F5 on #FDFDFD)
        constexpr float period = 44.0f;
        constexpr float stripeW = 17.0f;
        float u = (x + 0.5f) + (y + 0.5f - 70.0f) * 0.40f - stripeShift;
        float m = std::fmod(u, period);
        if (m < 0.0f) m += period;

        float sCov = 0.0f;
        if (m < stripeW) {
            sCov = std::clamp(std::min(m + 0.5f, stripeW - m + 0.5f), 0.0f, 1.0f);
        } else if (m > period - 0.5f) {
            sCov = std::clamp(m - (period - 0.5f), 0.0f, 1.0f);
        }

        // Opaque base color (blending between #FDFDFD and #ECEEF4)
        float bgR = 253.0f - sCov * 16.0f;
        float bgG = 253.0f - sCov * 14.0f;
        float bgB = 253.0f - sCov * 9.0f;

        if (fg[3] == 0) {
            outR = clampByte(bgR);
            outG = clampByte(bgG);
            outB = clampByte(bgB);
            outA = cMask;
            return;
        }

        // Porter-Duff foreground over animated stripe backdrop (fg is premultiplied)
        float invA = (255 - fg[3]) / 255.0f;
        float r = fg[2] + bgR * invA;
        float g = fg[1] + bgG * invA;
        float b = fg[0] + bgB * invA;
        outR = clampByte(r);
        outG = clampByte(g);
        outB = clampByte(b);
        outA = std::max(cMask, fg[3]);
    }

    // Fast per-frame compositor: animates sliding gray background stripes and applies
    // the 3-block right-to-left staggered broadcast wipe during Intro/Outro.
    void composeFrame(AnimMode mode, float animT, float stripeElapsed) {
        const size_t totalBytes = static_cast<size_t>(OVERLAY_W) * OVERLAY_H * 4;
        const float stripeShift = std::fmod(stripeElapsed * 16.0f, 44.0f); // Gentle 16 px/sec drift

        if (mode == AnimMode::None) {
            for (int y = 0; y < OVERLAY_H; ++y) {
                uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
                const uint8_t* fgRow = fgPixels_.data() + static_cast<size_t>(y) * OVERLAY_W * 4;
                const uint8_t* cRow = contentMask_.data() + static_cast<size_t>(y) * OVERLAY_W;

                if (y < 70) {
                    std::memcpy(dstRow, fgRow, static_cast<size_t>(OVERLAY_W) * 4);
                    continue;
                }

                for (int x = 0; x < OVERLAY_W; ++x) {
                    const uint8_t* fg = fgRow + x * 4;
                    if (cRow[x] == 0 || fg[3] == 255) {
                        std::memcpy(dstRow + x * 4, fg, 4);
                    } else {
                        uint8_t r, g, b, a;
                        sampleAnimatedCardPixel(x, y, stripeShift, r, g, b, a);
                        setPremul(dstRow + x * 4, r, g, b, a);
                    }
                }
            }
            if (cursorOverCard_) {
                drawUtgPointerCursor(pixels_, OVERLAY_W, OVERLAY_H, cursorX_, cursorY_);
            }
            return;
        }

        std::memset(pixels_, 0, totalBytes);

        constexpr float slant = 0.45f;
        constexpr float cy = OVERLAY_H * 0.5f;
        constexpr float uMin = 4.0f - cy * slant - 4.0f;
        constexpr float uMax = (OVERLAY_W - 4.0f) + cy * slant + 4.0f;
        constexpr float uSpan = uMax - uMin;

        if (mode == AnimMode::Intro) {
            float e1 = easeOutQuart((animT - 0.000f) / 0.340f);
            float e2 = easeOutQuart((animT - 0.080f) / 0.340f);
            float e3 = easeOutQuart((animT - 0.160f) / 0.340f);
            float e4 = easeOutQuart((animT - 0.235f) / 0.385f);

            float f1 = uMax - e1 * uSpan;
            float f2 = uMax - e2 * uSpan;
            float f3 = uMax - e3 * uSpan;
            float f4 = uMax - e4 * uSpan;

            for (int y = 0; y < OVERLAY_H; ++y) {
                uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
                const uint8_t* mRow = winMask_.data() + static_cast<size_t>(y) * OVERLAY_W;
                float yOff = (y + 0.5f - cy) * slant;

                for (int x = 0; x < OVERLAY_W; ++x) {
                    uint8_t wa = mRow[x];
                    if (wa == 0) continue;

                    float pxU = (x + 0.5f) - yOff;
                    float m1 = (e1 > 0.001f) ? std::clamp((pxU - f1) + 0.6f, 0.0f, 1.0f) : 0.0f;
                    if (m1 <= 0.0f) continue;

                    float m4 = (e4 > 0.001f) ? std::clamp((pxU - f4) + 0.6f, 0.0f, 1.0f) : 0.0f;
                    if (m4 >= 1.0f && m1 >= 1.0f) {
                        uint8_t cR, cG, cB, cA;
                        sampleAnimatedCardPixel(x, y, stripeShift, cR, cG, cB, cA);
                        setPremul(dstRow + x * 4, cR, cG, cB, cA);
                        continue;
                    }

                    float m2 = (e2 > 0.001f) ? std::clamp((pxU - f2) + 0.6f, 0.0f, 1.0f) : 0.0f;
                    float m3 = (e3 > 0.001f) ? std::clamp((pxU - f3) + 0.6f, 0.0f, 1.0f) : 0.0f;

                    float curR = 244.0f, curG = 56.0f, curB = 62.0f;
                    curR = curR * (1.0f - m2) + 59.0f  * m2;
                    curG = curG * (1.0f - m2) + 128.0f * m2;
                    curB = curB * (1.0f - m2) + 246.0f * m2;

                    curR = curR * (1.0f - m3) + 248.0f * m3;
                    curG = curG * (1.0f - m3) + 250.0f * m3;
                    curB = curB * (1.0f - m3) + 255.0f * m3;

                    float outA = (wa / 255.0f) * m1 * 0.98f;
                    if (m4 > 0.0f) {
                        uint8_t cR, cG, cB, cA;
                        sampleAnimatedCardPixel(x, y, stripeShift, cR, cG, cB, cA);
                        curR = curR * (1.0f - m4) + cR * m4;
                        curG = curG * (1.0f - m4) + cG * m4;
                        curB = curB * (1.0f - m4) + cB * m4;
                        outA = (wa / 255.0f) * m1 * (0.98f * (1.0f - m4) + (cA / 255.0f) * m4);
                    }
                    setPremul(dstRow + x * 4, clampByte(curR), clampByte(curG), clampByte(curB), clampByte(outA * 255.0f));
                }
            }
        } else { // AnimMode::Outro
            float e1 = easeOutQuart((animT - 0.000f) / 0.270f);
            float e2 = easeOutQuart((animT - 0.070f) / 0.270f);
            float e3 = easeOutQuart((animT - 0.140f) / 0.270f);
            float e4 = easeInOutCubic((animT - 0.215f) / 0.305f);

            float f1 = uMax - e1 * uSpan;
            float f2 = uMax - e2 * uSpan;
            float f3 = uMax - e3 * uSpan;
            float f4 = uMax - e4 * uSpan;

            for (int y = 0; y < OVERLAY_H; ++y) {
                uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
                const uint8_t* mRow = winMask_.data() + static_cast<size_t>(y) * OVERLAY_W;
                float yOff = (y + 0.5f - cy) * slant;

                for (int x = 0; x < OVERLAY_W; ++x) {
                    uint8_t wa = mRow[x];
                    if (wa == 0) continue;

                    float pxU = (x + 0.5f) - yOff;
                    float keepMask = (e4 > 0.001f) ? std::clamp((f4 - pxU) + 0.6f, 0.0f, 1.0f) : 1.0f;
                    if (keepMask <= 0.0f) continue;

                    float m1 = (e1 > 0.001f) ? std::clamp((pxU - f1) + 0.6f, 0.0f, 1.0f) : 0.0f;
                    if (m1 <= 0.0f && keepMask >= 1.0f) {
                        uint8_t cR, cG, cB, cA;
                        sampleAnimatedCardPixel(x, y, stripeShift, cR, cG, cB, cA);
                        setPremul(dstRow + x * 4, cR, cG, cB, cA);
                        continue;
                    }

                    float m2 = (e2 > 0.001f) ? std::clamp((pxU - f2) + 0.6f, 0.0f, 1.0f) : 0.0f;
                    float m3 = (e3 > 0.001f) ? std::clamp((pxU - f3) + 0.6f, 0.0f, 1.0f) : 0.0f;

                    float curR = 59.0f, curG = 128.0f, curB = 246.0f;
                    float baseA = 0.98f;
                    if (m1 < 1.0f) {
                        uint8_t cR, cG, cB, cA;
                        sampleAnimatedCardPixel(x, y, stripeShift, cR, cG, cB, cA);
                        curR = cR * (1.0f - m1) + 59.0f  * m1;
                        curG = cG * (1.0f - m1) + 128.0f * m1;
                        curB = cB * (1.0f - m1) + 246.0f * m1;
                        baseA = (cA / 255.0f) * (1.0f - m1) + 0.98f * m1;
                    }

                    curR = curR * (1.0f - m2) + 248.0f * m2;
                    curG = curG * (1.0f - m2) + 250.0f * m2;
                    curB = curB * (1.0f - m2) + 255.0f * m2;

                    curR = curR * (1.0f - m3) + 244.0f * m3;
                    curG = curG * (1.0f - m3) + 56.0f  * m3;
                    curB = curB * (1.0f - m3) + 62.0f  * m3;

                    float outA = (wa / 255.0f) * keepMask * baseA;
                    setPremul(dstRow + x * 4, clampByte(curR), clampByte(curG), clampByte(curB), clampByte(outA * 255.0f));
                }
            }
        }

    }

    void presentLayered(int screenX, int screenY) {
        presentLayeredWindow(hwnd_, memDC_, screenX, screenY, OVERLAY_W, OVERLAY_H);
    }

    void destroy() {
        if (memDC_ && oldBmp_) SelectObject(memDC_, oldBmp_);
        if (textDC_ && oldTextBmp_) SelectObject(textDC_, oldTextBmp_);
        if (fontTab_)     DeleteObject(fontTab_);
        if (fontUrl_)     DeleteObject(fontUrl_);
        if (fontHero_)    DeleteObject(fontHero_);
        if (fontEyebrow_) DeleteObject(fontEyebrow_);
        if (fontSub_)     DeleteObject(fontSub_);
        if (fontRow_)     DeleteObject(fontRow_);
        if (fontPill_)    DeleteObject(fontPill_);
        if (fontTime_)    DeleteObject(fontTime_);
        if (fontFoot_)    DeleteObject(fontFoot_);
        if (dib_)         DeleteObject(dib_);
        if (textDib_)     DeleteObject(textDib_);
        if (memDC_)       DeleteDC(memDC_);
        if (textDC_)      DeleteDC(textDC_);
        if (hwnd_)        DestroyWindow(hwnd_);
        hwnd_ = nullptr; memDC_ = nullptr; textDC_ = nullptr;
        dib_ = nullptr; textDib_ = nullptr;
        oldBmp_ = nullptr; oldTextBmp_ = nullptr;
        fontTab_ = fontUrl_ = fontHero_ = fontEyebrow_ = fontSub_ = fontRow_ = fontPill_ = fontTime_ = fontFoot_ = nullptr;
        pixels_ = nullptr; textPixels_ = nullptr;
        active_ = false; visible_ = false; animMode_ = AnimMode::None;
    }
};

} // namespace utg_speed

#endif // _WIN32
