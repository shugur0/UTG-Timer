#pragma once
// UTG-styled click-through Win32 layered overlay (C+D Slant Bevel + White Center Connector).
// Features:
//   - Embedded authentic UTG speedometer font ('0'-'9', '+', '-', '.', 's') with dynamic cyan/red coloring
//   - Glossy beveled slanted parallelogram ribbon (Runner Blue + White Connector + Tagger Red)
//   - Right-to-left 3-block staggered broadcast wipe animation (FIFA/Premier League style) on Match Start & End
// Zero external dependencies (standard user32 + gdi32 only). Never steals focus or blocks mouse clicks.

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
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "overlay_common.h"

namespace utg_speed {

class FavorOverlay {
public:
    static constexpr int OVERLAY_W = 310;
    static constexpr int OVERLAY_H = 64;

    static constexpr float INTRO_DURATION_SEC = 0.60f;
    static constexpr float OUTRO_DURATION_SEC = 0.56f;

    ~FavorOverlay() { destroy(); }

    bool init() {
        if (hwnd_) return true;

        hwnd_ = createClickThroughOverlayWindow("UTG_FavorOverlay_WndClass", "UTG Favor", OVERLAY_W, OVERLAY_H);
        if (!hwnd_) return false;

        if (!createTopDownDibPair(OVERLAY_W, OVERLAY_H,
                                  memDC_, dib_, oldBmp_, pixels_,
                                  textDC_, textDib_, oldTextBmp_, textPixels_)) {
            destroy();
            return false;
        }

        fontStatus_ = CreateFontA(
            -12, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
        return true;
    }

    void pumpMessages() { pumpOverlayMessages(hwnd_); }

    // Trigger right-to-left 3-block broadcast wipe IN when a match starts.
    void startIntro() {
        displayRatio_ = 0.5f;
        lastRenderedRatio_ = -1.0f;
        lastDiffTenths_ = -9999999;
        animMode_ = AnimMode::Intro;
        animStart_ = std::chrono::steady_clock::now();
        forceRedraw_ = true;
    }

    // Trigger right-to-left 3-block broadcast wipe OUT when a match ends.
    void startOutro(int64_t finalRunnerMs, int64_t finalTaggerMs, int violationCount, int64_t penaltyMs = 0) {
        if (!visible_) {
            animMode_ = AnimMode::None;
            return;
        }
        outroRunnerMs_ = finalRunnerMs;
        outroTaggerMs_ = finalTaggerMs;
        outroViolations_ = violationCount;
        outroPenaltyMs_ = penaltyMs;
        animMode_ = AnimMode::Outro;
        animStart_ = std::chrono::steady_clock::now();
        forceRedraw_ = true;
    }

    bool isPlayingOutro() const { return animMode_ == AnimMode::Outro; }
    bool isAnimating() const { return animMode_ != AnimMode::None; }

    void hide() {
        animMode_ = AnimMode::None;
        if (hwnd_ && visible_) {
            ShowWindow(hwnd_, SW_HIDE);
            visible_ = false;
        }
    }

    // Continue advancing the end-of-match outro animation until it finishes and auto-hides.
    void updateOutro(const RECT& gameRect) {
        if (animMode_ != AnimMode::Outro) {
            hide();
            return;
        }
        update(gameRect, outroRunnerMs_, outroTaggerMs_, false, outroViolations_, outroPenaltyMs_);
    }

    // Update position & animated C+D favor bar + colored (+/-) time diff relative to the Roblox window.
    void update(const RECT& gameRect, int64_t runnerMs, int64_t taggerMs, bool isPaused, int violationCount, int64_t penaltyMs = 0, const std::string& customBadge = "") {
        if (!hwnd_) return;

        int winW = static_cast<int>(gameRect.right - gameRect.left);
        int winH = static_cast<int>(gameRect.bottom - gameRect.top);
        if (winW < OVERLAY_W + 20 || winH < 160) {
            hide();
            return;
        }

        // Bottom-center of Roblox window: clear of top-center Classic logo, left menu icons,
        // bottom-left speedometer/role HUD, and bottom-right keystrokes/XP bar.
        int x = static_cast<int>(gameRect.left) + (winW - OVERLAY_W) / 2;
        int y = static_cast<int>(gameRect.bottom) - OVERLAY_H - 8;

        float animElapsed = 0.0f;
        if (animMode_ != AnimMode::None) {
            animElapsed = std::chrono::duration<float>(
                std::chrono::steady_clock::now() - animStart_).count();
            if (animMode_ == AnimMode::Intro && animElapsed >= INTRO_DURATION_SEC) {
                animMode_ = AnimMode::None;
                forceRedraw_ = true;
            } else if (animMode_ == AnimMode::Outro && animElapsed >= OUTRO_DURATION_SEC) {
                hide();
                return;
            }
        }

        int64_t effTaggerMs = taggerMs + penaltyMs;
        int64_t totalMs = runnerMs + effTaggerMs;
        float targetRatio = (totalMs > 0)
            ? std::clamp(static_cast<float>(runnerMs) / static_cast<float>(totalMs), 0.0f, 1.0f)
            : 0.5f;

        double diffSec = static_cast<double>(runnerMs - effTaggerMs) / 1000.0;
        int diffTenths = static_cast<int>(std::llround(diffSec * 10.0));

        // Freeze ratio drift during outro so the final match split wipes off cleanly
        if (animMode_ != AnimMode::Outro) {
            displayRatio_ += (targetRatio - displayRatio_) * 0.22f;
            if (std::fabs(targetRatio - displayRatio_) < 0.0005f) {
                displayRatio_ = targetRatio;
            }
        }

        bool isAnimating = (animMode_ != AnimMode::None);
        bool needsRedraw = !visible_ ||
            forceRedraw_ ||
            isAnimating ||
            (diffTenths != lastDiffTenths_) ||
            (isPaused != lastPaused_) ||
            (violationCount != lastViolations_) ||
            (penaltyMs / 100 != lastPenaltyTenths_) ||
            (customBadge != lastBadge_) ||
            (std::fabs(displayRatio_ - lastRenderedRatio_) > 0.001f);

        bool moved = (x != lastX_ || y != lastY_);

        if (needsRedraw) {
            renderFrame(displayRatio_, diffTenths, isPaused, violationCount, penaltyMs, customBadge, animMode_, animElapsed);
            presentLayered(x, y);
            forceRedraw_ = false;
            lastDiffTenths_ = diffTenths;
            lastPaused_ = isPaused;
            lastViolations_ = violationCount;
            lastPenaltyTenths_ = penaltyMs / 100;
            lastBadge_ = customBadge;
            lastRenderedRatio_ = displayRatio_;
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
    }

private:
    std::string lastBadge_;
    enum class AnimMode { None, Intro, Outro };

    HWND hwnd_ = nullptr;
    HDC memDC_ = nullptr;
    HDC textDC_ = nullptr;
    HBITMAP dib_ = nullptr;
    HBITMAP textDib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    HGDIOBJ oldTextBmp_ = nullptr;
    HFONT fontStatus_ = nullptr;
    uint8_t* pixels_ = nullptr;
    uint8_t* textPixels_ = nullptr;

    bool visible_ = false;
    bool forceRedraw_ = true;
    int lastX_ = -99999, lastY_ = -99999;
    int lastDiffTenths_ = -9999999;
    bool lastPaused_ = false;
    int lastViolations_ = 0;
    int64_t lastPenaltyTenths_ = 0;
    float displayRatio_ = 0.5f;
    float lastRenderedRatio_ = -1.0f;

    AnimMode animMode_ = AnimMode::None;
    std::chrono::steady_clock::time_point animStart_{};
    int64_t outroRunnerMs_ = 0;
    int64_t outroTaggerMs_ = 0;
    int outroViolations_ = 0;
    int64_t outroPenaltyMs_ = 0;

    void drawUtgDiffCentered(const std::string& text, int topY, int dxOffset,
                             uint8_t fillR, uint8_t fillG, uint8_t fillB, float alphaScale)
    {
        drawUtgDiffText(pixels_, OVERLAY_W, OVERLAY_H, text, topY, dxOffset, 6,
                        fillR, fillG, fillB, 10, 12, 16, 2.3f, alphaScale);
    }

    void drawSmallOutlined(const std::string& text, RECT rc, UINT alignFlags,
                           uint8_t r, uint8_t g, uint8_t b, float alphaScale = 1.0f)
    {
        if (text.empty() || alphaScale <= 0.01f || !textDC_ || !textPixels_ || !fontStatus_) return;

        int x0 = std::max(0, static_cast<int>(rc.left) - 4);
        int x1 = std::min(OVERLAY_W, static_cast<int>(rc.right) + 4);
        int y0 = std::max(0, static_cast<int>(rc.top) - 4);
        int y1 = std::min(OVERLAY_H, static_cast<int>(rc.bottom) + 4);

        for (int y = y0; y < y1; ++y) {
            std::memset(textPixels_ + (static_cast<size_t>(y) * OVERLAY_W + x0) * 4,
                        0, static_cast<size_t>(x1 - x0) * 4);
        }

        HGDIOBJ prevFont = SelectObject(textDC_, fontStatus_);
        SetBkMode(textDC_, TRANSPARENT);
        SetTextColor(textDC_, RGB(255, 255, 255));
        DrawTextA(textDC_, text.c_str(), -1, &rc, alignFlags | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        SelectObject(textDC_, prevFont);

        for (int y = y0; y < y1; ++y) {
            uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
            for (int x = x0; x < x1; ++x) {
                uint8_t maxCov = 0;
                for (int dy = -2; dy <= 2; ++dy) {
                    int sy = y + dy;
                    if (sy < y0 || sy >= y1) continue;
                    const uint8_t* srow = textPixels_ + static_cast<size_t>(sy) * OVERLAY_W * 4;
                    for (int dx = -2; dx <= 2; ++dx) {
                        if (dx * dx + dy * dy > 5) continue;
                        int sx = x + dx;
                        if (sx < x0 || sx >= x1) continue;
                        if (srow[sx * 4 + 2] > maxCov) maxCov = srow[sx * 4 + 2];
                    }
                }
                if (maxCov > 0) {
                    uint8_t oa = clampByte((static_cast<float>(maxCov) * 224.0f / 255.0f) * alphaScale);
                    blendPremul(dstRow + x * 4, 10, 12, 16, oa);
                }
            }
        }

        for (int y = y0; y < y1; ++y) {
            const uint8_t* srcRow = textPixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
            uint8_t* dstRow = pixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
            for (int x = x0; x < x1; ++x) {
                uint8_t cov = srcRow[x * 4 + 2];
                if (cov > 0) {
                    uint8_t fa = clampByte((static_cast<float>(cov) * 245.0f / 255.0f) * alphaScale);
                    blendPremul(dstRow + x * 4, r, g, b, fa);
                }
            }
        }
    }

    static inline void shadeAccentBlock(
        float baseR, float baseG, float baseB,
        float deepR, float deepG, float deepB,
        float gloss, float lip, float topBevel,
        float& outR, float& outG, float& outB)
    {
        float r = std::clamp(baseR + gloss * 48.0f, 0.0f, 255.0f);
        float g = std::clamp(baseG + gloss * 68.0f, 0.0f, 255.0f);
        float b = std::clamp(baseB + gloss * 68.0f, 0.0f, 255.0f);
        r = r * (1.0f - lip * 0.62f) + deepR * (lip * 0.62f);
        g = g * (1.0f - lip * 0.62f) + deepG * (lip * 0.62f);
        b = b * (1.0f - lip * 0.62f) + deepB * (lip * 0.62f);
        outR = std::min(255.0f, r + topBevel * 64.0f);
        outG = std::min(255.0f, g + topBevel * 64.0f);
        outB = std::min(255.0f, b + topBevel * 64.0f);
    }

    void renderFrame(float ratio, int diffTenths, bool isPaused, int violationCount, int64_t penaltyMs,
                     const std::string& customBadge, AnimMode animMode, float animT)
    {
        std::memset(pixels_, 0, static_cast<size_t>(OVERLAY_W) * OVERLAY_H * 4);

        const float barL  = 16.0f;
        const float barR  = OVERLAY_W - 16.0f;
        const float barT  = 39.0f;
        const float barB  = 53.0f;
        const float barW  = barR - barL;
        const float barH  = barB - barT;
        const float barCx = 0.5f * (barL + barR);
        const float barCy = 0.5f * (barT + barB);
        const float barHx = 0.5f * barW;
        const float barHy = 0.5f * barH;
        const float slant = 0.62f;

        const float clampedRatio = std::clamp(ratio, 0.0f, 1.0f);
        const float splitU = barL + clampedRatio * barW;
        const float connHalfW = 2.0f; // Crisp ~4px white slanted connecting bar between blue & red blocks

        // Precompute broadcast 3-block right-to-left wipe fronts for Intro / Outro
        float introE1 = 0.0f, introE2 = 0.0f, introE3 = 0.0f;
        float introF1 = barR, introF2 = barR, introF3 = barR;

        float outroE1 = 0.0f, outroE2 = 0.0f, outroE3 = 0.0f, outroE4 = 0.0f;
        float outroF1 = barR, outroF2 = barR, outroF3 = barR, outroF4 = barR;

        float pipAlpha = 1.0f;
        float textAlpha = 1.0f;
        int textDx = 0;

        if (animMode == AnimMode::Intro) {
            // 3 staggered blocks sweep right-to-left: Red (0ms) -> White (85ms) -> Live Favor Bar (175ms)
            introE1 = easeOutQuart((animT - 0.000f) / 0.340f);
            introE2 = easeOutQuart((animT - 0.085f) / 0.340f);
            introE3 = easeOutQuart((animT - 0.175f) / 0.385f);
            introF1 = barR - introE1 * barW;
            introF2 = barR - introE2 * barW;
            introF3 = barR - introE3 * barW;

            pipAlpha = (introE3 > 0.0f) ? std::clamp((barCx - introF3) / 18.0f + 0.5f, 0.0f, 1.0f) : 0.0f;
            float tu = easeOutCubic((animT - 0.24f) / 0.30f);
            textAlpha = tu;
            textDx = static_cast<int>(std::lround((1.0f - tu) * 16.0f));
        } else if (animMode == AnimMode::Outro) {
            // 3 staggered blocks sweep right-to-left over the live bar and retract cleanly off to the left:
            // Blue (0ms) -> White (75ms) -> Red (150ms) -> Erase tail (230ms)
            outroE1 = easeOutQuart((animT - 0.000f) / 0.280f);
            outroE2 = easeOutQuart((animT - 0.075f) / 0.280f);
            outroE3 = easeOutQuart((animT - 0.150f) / 0.280f);
            outroE4 = easeInOutCubic((animT - 0.230f) / 0.310f);
            outroF1 = barR - outroE1 * barW;
            outroF2 = barR - outroE2 * barW;
            outroF3 = barR - outroE3 * barW;
            outroF4 = barR - outroE4 * barW;

            pipAlpha = std::clamp((outroF1 - barCx) / 18.0f + 0.5f, 0.0f, 1.0f);
            float tu = easeOutCubic(animT / 0.24f);
            textAlpha = 1.0f - tu;
            textDx = -static_cast<int>(std::lround(tu * 14.0f));
        }

        for (int y = 0; y < OVERLAY_H; ++y) {
            uint8_t* row = pixels_ + static_cast<size_t>(y) * OVERLAY_W * 4;
            float py = y + 0.5f;
            if (py < barT - 3.0f || py > barB + 5.0f) continue;

            float v = std::clamp((py - barT) / barH, 0.0f, 1.0f);
            float vDist = (v - 0.28f) / 0.34f;
            float gloss = std::exp(-(vDist * vDist)) * 0.24f - (v * v) * 0.14f;
            float lip = std::clamp(py - (barB - 3.2f), 0.0f, 1.0f);
            float topBevel = (py >= barT) ? std::clamp(2.1f - (py - barT), 0.0f, 1.0f) : 0.0f;

            // Precompute beveled solid colors for the 3-block broadcast wipe (row-constant!)
            float redBlkR, redBlkG, redBlkB;
            float whtBlkR, whtBlkG, whtBlkB;
            float bluBlkR, bluBlkG, bluBlkB;
            shadeAccentBlock(244.0f, 56.0f, 62.0f, 165.0f, 20.0f, 24.0f, gloss, lip, topBevel, redBlkR, redBlkG, redBlkB);
            shadeAccentBlock(244.0f, 248.0f, 255.0f, 190.0f, 204.0f, 222.0f, gloss, lip, topBevel, whtBlkR, whtBlkG, whtBlkB);
            shadeAccentBlock(59.0f, 132.0f, 246.0f, 24.0f, 68.0f, 182.0f, gloss, lip, topBevel, bluBlkR, bluBlkG, bluBlkB);

            for (int x = 0; x < OVERLAY_W; ++x) {
                float px = x + 0.5f;
                uint8_t* dst = row + x * 4;

                float pxU = px - (py - barCy) * slant;
                float dFull = sdRoundRect(pxU, py, barCx, barCy, barHx, barHy, 2.6f);
                float fullCov = std::clamp(0.75f - dFull, 0.0f, 1.0f);

                if (fullCov > 0.0f) {
                    // Compute live C+D Slant Bevel bar color (Runner Blue + White Center Connector + Tagger Red)
                    float uL = (px - barL) - (py - barT) * slant;
                    float bS1 = smoothBand(uL, 34.0f, 54.0f);
                    float bS2 = smoothBand(uL, 60.0f, 69.0f);

                    float uR = (barR - px) + (py - barT) * slant;
                    float rS1 = smoothBand(uR, 34.0f, 54.0f);
                    float rS2 = smoothBand(uR, 60.0f, 69.0f);

                    float bR = 59.0f  + gloss * 72.0f + bS1 * 40.0f + bS2 * 78.0f;
                    float bG = 128.0f + gloss * 82.0f + bS1 * 32.0f + bS2 * 60.0f;
                    float bB = 246.0f + gloss * 35.0f + bS1 * 9.0f  + bS2 * 9.0f;

                    float rR = 244.0f + gloss * 35.0f + rS1 * 10.0f + rS2 * 13.0f;
                    float rG = 54.0f  + gloss * 68.0f + rS1 * 48.0f + rS2 * 90.0f;
                    float rB = 58.0f  + gloss * 68.0f + rS1 * 48.0f + rS2 * 90.0f;

                    float sideT = std::clamp(splitU - pxU + 0.5f, 0.0f, 1.0f);
                    float liveR = std::clamp(bR * sideT + rR * (1.0f - sideT), 0.0f, 255.0f);
                    float liveG = std::clamp(bG * sideT + rG * (1.0f - sideT), 0.0f, 255.0f);
                    float liveB = std::clamp(bB * sideT + rB * (1.0f - sideT), 0.0f, 255.0f);

                    float deepR = 24.0f * sideT + 162.0f * (1.0f - sideT);
                    float deepG = 68.0f * sideT + 20.0f  * (1.0f - sideT);
                    float deepB = 182.0f * sideT + 24.0f * (1.0f - sideT);
                    liveR = liveR * (1.0f - lip * 0.68f) + deepR * (lip * 0.68f);
                    liveG = liveG * (1.0f - lip * 0.68f) + deepG * (lip * 0.68f);
                    liveB = liveB * (1.0f - lip * 0.68f) + deepB * (lip * 0.68f);

                    liveR = std::min(255.0f, liveR + topBevel * 70.0f);
                    liveG = std::min(255.0f, liveG + topBevel * 70.0f);
                    liveB = std::min(255.0f, liveB + topBevel * 70.0f);
                    float liveA = 0.74f;

                    // Crisp beveled white connecting bar in the middle bridging the two slant blocks
                    if (clampedRatio > 0.015f && clampedRatio < 0.985f) {
                        float connT = std::clamp((connHalfW - std::fabs(pxU - splitU)) + 0.6f, 0.0f, 1.0f);
                        if (connT > 0.0f) {
                            float cR = std::min(255.0f, 248.0f * (1.0f - lip * 0.20f) + 195.0f * (lip * 0.20f) + topBevel * 12.0f);
                            float cG = std::min(255.0f, 251.0f * (1.0f - lip * 0.18f) + 208.0f * (lip * 0.18f) + topBevel * 12.0f);
                            float cB = std::min(255.0f, 255.0f * (1.0f - lip * 0.14f) + 224.0f * (lip * 0.14f) + topBevel * 12.0f);
                            liveR = liveR * (1.0f - connT) + cR * connT;
                            liveG = liveG * (1.0f - connT) + cG * connT;
                            liveB = liveB * (1.0f - connT) + cB * connT;
                            liveA = liveA * (1.0f - connT) + 0.94f * connT;
                        }
                    }

                    if (animMode == AnimMode::None) {
                        blendPremul(dst, clampByte(liveR), clampByte(liveG), clampByte(liveB),
                                    clampByte(fullCov * liveA * 255.0f));
                    } else if (animMode == AnimMode::Intro) {
                        float m1 = (introE1 > 0.001f) ? std::clamp((pxU - introF1) + 0.6f, 0.0f, 1.0f) : 0.0f;
                        if (m1 > 0.0f) {
                            float m2 = (introE2 > 0.001f) ? std::clamp((pxU - introF2) + 0.6f, 0.0f, 1.0f) : 0.0f;
                            float m3 = (introE3 > 0.001f) ? std::clamp((pxU - introF3) + 0.6f, 0.0f, 1.0f) : 0.0f;

                            float curR = redBlkR, curG = redBlkG, curB = redBlkB, curA = 0.80f;
                            curR = curR * (1.0f - m2) + whtBlkR * m2;
                            curG = curG * (1.0f - m2) + whtBlkG * m2;
                            curB = curB * (1.0f - m2) + whtBlkB * m2;
                            curA = curA * (1.0f - m2) + 0.90f * m2;

                            curR = curR * (1.0f - m3) + liveR * m3;
                            curG = curG * (1.0f - m3) + liveG * m3;
                            curB = curB * (1.0f - m3) + liveB * m3;
                            curA = curA * (1.0f - m3) + liveA * m3;

                            blendPremul(dst, clampByte(curR), clampByte(curG), clampByte(curB),
                                        clampByte(fullCov * m1 * curA * 255.0f));
                        }
                    } else { // AnimMode::Outro
                        // Keep only pixels to the left of the trailing erase front (outroF4)
                        float keepMask = (outroE4 > 0.001f) ? std::clamp((outroF4 - pxU) + 0.6f, 0.0f, 1.0f) : 1.0f;
                        if (keepMask > 0.0f) {
                            float m1 = (outroE1 > 0.001f) ? std::clamp((pxU - outroF1) + 0.6f, 0.0f, 1.0f) : 0.0f;
                            float m2 = (outroE2 > 0.001f) ? std::clamp((pxU - outroF2) + 0.6f, 0.0f, 1.0f) : 0.0f;
                            float m3 = (outroE3 > 0.001f) ? std::clamp((pxU - outroF3) + 0.6f, 0.0f, 1.0f) : 0.0f;

                            float curR = liveR, curG = liveG, curB = liveB, curA = liveA;
                            curR = curR * (1.0f - m1) + bluBlkR * m1;
                            curG = curG * (1.0f - m1) + bluBlkG * m1;
                            curB = curB * (1.0f - m1) + bluBlkB * m1;
                            curA = curA * (1.0f - m1) + 0.80f * m1;

                            curR = curR * (1.0f - m2) + whtBlkR * m2;
                            curG = curG * (1.0f - m2) + whtBlkG * m2;
                            curB = curB * (1.0f - m2) + whtBlkB * m2;
                            curA = curA * (1.0f - m2) + 0.90f * m2;

                            curR = curR * (1.0f - m3) + redBlkR * m3;
                            curG = curG * (1.0f - m3) + redBlkG * m3;
                            curB = curB * (1.0f - m3) + redBlkB * m3;
                            curA = curA * (1.0f - m3) + 0.82f * m3;

                            blendPremul(dst, clampByte(curR), clampByte(curG), clampByte(curB),
                                        clampByte(fullCov * keepMask * curA * 255.0f));
                        }
                    }
                }

                // Clean white 50% center triangle pip aligned to bottom-center of slanted ribbon
                if (pipAlpha > 0.01f && py >= barB + 0.8f && py <= barB + 4.0f) {
                    float pipCx = barCx + (barB + 2.0f - barCy) * slant;
                    float halfW = std::max(0.0f, 3.2f - (py - (barB + 0.8f)));
                    if (std::fabs(px - pipCx) <= halfW) {
                        blendPremul(dst, 255, 255, 255, clampByte(224.0f * pipAlpha));
                    }
                }
            }
        }

        // Dynamic colored UTG speedometer font text:
        //   Positive (+) -> Runner Cyan-Blue | Negative (-) -> Tagger Red | Zero (0.0s) -> White
        uint8_t numR = 255, numG = 255, numB = 255;
        if (diffTenths > 0) {
            numR = 88; numG = 212; numB = 255;
        } else if (diffTenths < 0) {
            numR = 255; numG = 86; numB = 92;
        }
        drawUtgDiffCentered(formatDiffTenths(diffTenths), 2, textDx, numR, numG, numB, textAlpha);

        // Minimal status tag on the right only when paused or >40 cap violated
        if (!customBadge.empty()) {
            RECT rcSt{OVERLAY_W - 142, 12, OVERLAY_W - 8, 30};
            drawSmallOutlined(customBadge, rcSt, DT_RIGHT, 255, 214, 92, textAlpha);
        } else if (isPaused) {
            RECT rcSt{OVERLAY_W - 92, 12, OVERLAY_W - 12, 30};
            drawSmallOutlined("PAUSED", rcSt, DT_RIGHT, 255, 214, 92, textAlpha);
        } else if (violationCount > 0) {
            RECT rcSt{OVERLAY_W - 134, 12, OVERLAY_W - 12, 30};
            char pBuf[32];
            if (penaltyMs > 0) {
                std::snprintf(pBuf, sizeof(pBuf), ">40 -%.0fs", penaltyMs / 1000.0);
            } else {
                std::snprintf(pBuf, sizeof(pBuf), ">40 x%d", violationCount);
            }
            drawSmallOutlined(pBuf, rcSt, DT_RIGHT, 255, 118, 82, textAlpha);
        }
    }

    void presentLayered(int screenX, int screenY) {
        presentLayeredWindow(hwnd_, memDC_, screenX, screenY, OVERLAY_W, OVERLAY_H);
    }

    void destroy() {
        if (memDC_ && oldBmp_) SelectObject(memDC_, oldBmp_);
        if (textDC_ && oldTextBmp_) SelectObject(textDC_, oldTextBmp_);
        if (fontStatus_) DeleteObject(fontStatus_);
        if (dib_) DeleteObject(dib_);
        if (textDib_) DeleteObject(textDib_);
        if (memDC_) DeleteDC(memDC_);
        if (textDC_) DeleteDC(textDC_);
        if (hwnd_) DestroyWindow(hwnd_);
        hwnd_ = nullptr; memDC_ = nullptr; textDC_ = nullptr;
        dib_ = nullptr; textDib_ = nullptr;
        oldBmp_ = nullptr; oldTextBmp_ = nullptr;
        fontStatus_ = nullptr;
        pixels_ = nullptr; textPixels_ = nullptr;
        visible_ = false;
        animMode_ = AnimMode::None;
    }
};

} // namespace utg_speed

#endif // _WIN32
