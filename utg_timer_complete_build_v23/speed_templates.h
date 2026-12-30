#pragma once
// Auto-extracted 3-state (White / Black / Ignore) speedometer templates for Untitled Tag Game.
// Resolution-independent: call calibrateFromZero(...) on [F5] while standing still at 0 speed,
// then call readSpeed(...) on a small BGRA capture strip every frame.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <queue>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace utg_speed {

struct MasterTemplate {
    int gridW;
    int gridH;
    float lsbNorm;   // White-core left edge offset from text origin, in units of digit height H
    float advNorm;   // Cursor advance after this glyph, in units of H
    float dyNorm;    // White-core top edge offset from baseline top Y, in units of H
    float wNorm;     // White-core width in units of H
    float hNorm;     // White-core height in units of H
    float padNorm;   // Padding around white core on each side of the template grid, in units of H
    const char* rows; // Flat gridW * gridH string: 'W' = white core, 'B' = black outline, '.' = ignore
};

constexpr float RUNNER_GAP_NORM = 1.0448f; // Gap from end of last digit advance to runner white-core left edge

static constexpr const char* GLYPH_0_DATA =
    "......................"
    "............BBB......."
    ".........BBB...BB....."
    "........BB.......B...."
    ".......B...WWWW...B..."
    "......B..WWWWWWWW....."
    ".....B..WWWW..WWW....."
    "....B..WWW.....WWW...."
    "...BB.WWW..BB...WW...."
    "..BB..WW...BBB..WW...."
    "..BB.WW.....BB..WW...."
    "..B..WW......B..WW...."
    ".BB..WW......B..WW...."
    ".BB.WW.......B..WW...."
    ".B..WW......B..WW....."
    ".B..WW......B..WW....."
    "BB..WW.....B..WW......"
    "BB..WW..BBBB..WW......"
    "BB..WWW.BBB..WW......."
    ".B..WWW.....WWW......."
    ".BB..WWW..WWWW........"
    "..B..WWWWWWW.........."
    "..BB...WWW............"
    "...BB................."
    "....BBBBBB............"
    ".......B.............."
    "......................";

static constexpr const char* GLYPH_1_DATA =
    "..............B..."
    ".............BBB.."
    "...........BB....."
    "..........BB......"
    ".........B...W...."
    ".......BB..WWW...."
    "......BB..WWW....."
    "....BB...WWWW....."
    "...BB...WWWWW....."
    "...BB..WWWWWW....."
    "...BB..WWWWW......"
    "...BBB....WW......"
    "....BBB...WW......"
    ".....BBB..WW......"
    "......B..WWW......"
    "......B..WW......."
    "......B..WW......."
    ".....BB..WW......."
    ".....B...W..B....."
    "..BBBB..WW..BB...."
    ".BBB....WW....B..."
    ".BB..WWWWWWW......"
    ".B..WWWWWWWW......"
    ".B..WWWWWWWW......"
    "BB................"
    ".BBBBBBBBBBB......"
    ".................."
    "..................";

static constexpr const char* GLYPH_2_DATA =
    "......................"
    "............BBBB......"
    ".........BBB....BB...."
    "........BB........B..."
    "......BB...WWWWW...B.."
    ".....BB..WWWWWWWWW...."
    "....BB..WWWW...WWW...."
    "....B..WWW......WW...."
    "....BB..W..BBB..WW...."
    "....BBB...BBBB.WWW...."
    ".....BBB.BBBB..WW....."
    "......BBBBB...WWW....."
    ".......BBB...WWW......"
    "......BB...WWWW......."
    ".....B...WWWW........."
    "....B...WWW..........."
    "...B...WWW...B........"
    "..BB..WW...BB........."
    "..B..WWW..BBBBBBBB...."
    ".BB..WW..........B...."
    ".B..WWWW.............."
    ".B..WWWWWWWWWWW......."
    ".B..WWWWWWWWWWW......."
    "BB...................."
    ".BBBBBBBBBBBBBB......."
    "......................"
    "......................";

static constexpr const char* GLYPH_3_DATA =
    "......................"
    "............BBB......."
    ".........BBBBBBBB....."
    ".......BBB.......B...."
    "......BB...WWWWW......"
    "....BB...WWWWWWWW....."
    "....BB..WWW...WWWW...."
    "....BB.........WWW...."
    ".....BB...BBB..WWW...."
    "......BBB.....WWW....."
    "......BB...WWWWW......"
    "......BB..WWWWW......."
    "......BB..WWWWWW......"
    "......BB...WWWWW......"
    "......BB.....WWWW....."
    ".....BBBBBBB..WWW....."
    "..BBB..BBBBB..WW......"
    ".BB.....B.BB..WW......"
    ".B...W...BB...WW......"
    ".B..WWW.....WWW......."
    ".BB.WWWWW..WWWW......."
    ".BB..WWWWWWWW........."
    "..BB...WWWW..........."
    "...BB................."
    "....BBBBBB............"
    "......BBB............."
    "......................";

static constexpr const char* GLYPH_4_DATA =
    ".................B..."
    "................B...."
    "...............B....."
    "..............B......"
    ".............B..W...."
    "............BB..W...."
    "...........BB..WW...."
    "..........BB..WWW...."
    ".........BB..WWW....."
    ".........B..WWWW....."
    "........B..WWWWW....."
    ".......B..WWWWWW....."
    "......B..WWWWWW......"
    ".....B...WW..WW..B..."
    "....B...WW...WW..BB.."
    "...BB..WWW...WW...B.."
    "..BB..WWWWWWWWWW....."
    "..B..WWWWWWWWWWW....."
    "....WWWWWWWWWWWW....."
    ".B..........WW......."
    ".BBBBBBBBB..WW......."
    "........BB.WWW......."
    "........BB.WW........"
    "........BB..........."
    "........BBB.........."
    ".........BBB........."
    ".....................";

static constexpr const char* GLYPH_5_DATA =
    "......................."
    "........BBBBBBBBBBBB..."
    ".......BBBBBBBBBBBBBB.."
    "......B................"
    "......B..WWWWWWWWWW...."
    ".....BB.WWWWWWWWWW....."
    ".....B..WWW............"
    ".....B..WW............."
    "....BB.WWWWWW....BB...."
    "....B..WWWWWWWWW......."
    "...BB..WWWWWWWWW......."
    "...BB..WWW....WWW......"
    "...B..WWW......WW......"
    "...B......BBB..WW......"
    "...BBB.....BB..WW......"
    "...BBBBB....B..WW......"
    "..BBB..B...BB..WW......"
    ".BB.....B..B..WW......."
    ".B...W..BBB..WWW......."
    "BB..WWW.....WWW........"
    ".BB.WWWW...WWW........."
    ".BB..WWWWWWWW.........."
    "..BB...WWWW............"
    "...BB.................."
    "....BBBBBB............."
    "......BBB.............."
    ".......................";

static constexpr const char* GLYPH_6_DATA =
    "...................."
    "..............BB...."
    "............BBBBB..."
    "...........BB......."
    ".........BB...W....."
    "........B...WWW....."
    ".......B...WWW......"
    "......B..WWW...B...."
    ".....B..WWW...BB...."
    "....B..WWW....BB...."
    "...BB..WWWWW....B..."
    "..BB..WWWWWWWWW....."
    "..BB..WWWWWWWWW....."
    ".BB..WWW.....WWW...."
    ".BB..WW..BBB..WW...."
    ".BB.WW..B.BB..WW...."
    ".B..WW....BB..WW...."
    ".B..WW..B.BB..W....."
    ".B..WW..BBB..WW....."
    "BB..WWW.....WW......"
    "BBB.WWWW..WWWW......"
    ".BB..WWWWWWW........"
    "..BB..WWWW.........."
    "..BBB..............."
    "....BBBBBB.........."
    ".......BB..........."
    "....................";

static constexpr const char* GLYPH_7_DATA =
    "......................."
    ".....BBBBBBBBBBBBBBB..."
    "....BBBBBBBBBBBBBBBBB.."
    "...BB.................."
    "...BB..WWWWWWWWWWWW...."
    "...BB.WWWWWWWWWWWW....."
    "...BB........WWWW......"
    "...BB.........WW......."
    "....BB.BBBB...WW......."
    ".........BB..WW........"
    ".........B..WWW........"
    "........BB.WWW........."
    ".......BB..WW.........."
    ".......B..WW..........."
    "......B..WWW..........."
    ".....BB..WW............"
    ".....B..WW............."
    "....B..WW.............."
    "...B...WW.............."
    "...B..WW..............."
    "..B..WW................"
    ".BB.WWW................"
    "BB..WW................."
    "BB....................."
    ".BB...................."
    "...BBB................."
    ".......................";

static constexpr const char* GLYPH_8_DATA =
    "......................"
    "............BBB......."
    "..........BBBBBBB....."
    "........BB.......B...."
    ".......B....WWWW......"
    "......B..WWWWWWWW....."
    ".....B...WWW..WWWW...."
    "....BB..WW.....WWW...."
    "....B..WWW.BB...WW...."
    "....B..WWW.....WW....."
    "....B..WWW....WWW....."
    "....B..WWWWWWWWW......"
    "....B...WWWWWWW......."
    "...BB..WWWWWWWWW......"
    "..BB..WWW...WWWW......"
    "..B..WWW.....WWW......"
    ".BB..WW..BBB..WW......"
    ".BB..WW..BBB..WW......"
    ".B..WWW..BB...WW......"
    "BBB.WWW......WWW......"
    ".BB.WWWWW..WWWW......."
    ".BB..WWWWWWWW........."
    "..BB...WWWW..........."
    "...BB................."
    "....BBBBBBB..........."
    "......................"
    "......................";

static constexpr const char* GLYPH_9_DATA =
    "...................."
    "..........BBB......."
    ".......BBBBBBBB....."
    "......BB.......B...."
    ".....B....WWW......."
    "....B..WWWWWWWW....."
    "..BB..WWWW..WWWW...."
    ".BB..WWW.....WWW...."
    ".BB..WW..BBB..WW...."
    ".B..WWW..BBB..WW...."
    "BB..WW.....B..WW...."
    "BB..WW....BB..WW...."
    "BB..WW..BBB..WW....."
    "BB..WW......WWW....."
    "BB..WWWWWWWWWWW....."
    ".B..WWWWWWWWWW......"
    ".BB...WWWWWWWW......"
    "..BB......WWW......."
    "...BBBB..WWW........"
    "...BB...WWW........."
    "..B...WWWW.........."
    ".BB.WWWW............"
    ".BB..WW............."
    ".BB................."
    "..BB................"
    "...BB..............."
    "....................";

static constexpr const char* GLYPH_R_DATA =
    "................BBBB.........."
    "..............BBBBBBBB........"
    ".............BB......BB......."
    "............BB........BB......"
    "...........BBB.WWWWW..BB......"
    ".........BBB...WWWWW..BB......"
    ".......BBB....WWWWWW..BB......"
    ".....BBB....WWWWWWWW..BBBB...."
    "....BB.....WWWWWWWWW..BBBBBB.."
    "...BB....WWWWWWWWWWW.......B.."
    "...B...WWWWWWWWWWWWWW......BB."
    "...B..WWWWWWWWWWWWWWWWWWWW..B."
    "...B...WWWWWWWWWWWWWWWWWWW..BB"
    "...BB..WWWWWWWWWWWWWWWWWWW..BB"
    "....B...W...WWWWWWWWWWWWW...B."
    ".....B......WWWWWWWWW......BB."
    ".....BBBBB..WWWWWWW.....BBBB.."
    ".....BBBB..WWWWWWWW...BBBB...."
    "....BBB....WWWWWWWWW...BB....."
    "..BBB....WWWW...WWWWW...BB...."
    ".BB....WWWWWW....WWWWW...BB..."
    ".B...WWWWWWWW.....WWWWW...BB.."
    "BB..WWWWWWWW...B...WWWWW...BB."
    "BB..WWWWWW....BBB...WWWWW..BB."
    ".BB..WWW....BBB.BB...WWWW..BB."
    ".BB.......BBB....BB...WW...BB."
    "..BB....BBB.......BBB.....BB.."
    "...BBBBBB..........BBB...BB..."
    ".....BB.............BBBBBB...."
    ".......................B......";

static constexpr std::array<MasterTemplate, 11> MASTER_TEMPLATES = {{
    {22, 27, 0.0970f, 0.9216f, 0.0000f, 0.7388f, 1.0000f, 0.1791f, GLYPH_0_DATA},
    {18, 28, 0.0149f, 0.6455f, -0.0149f, 0.5299f, 1.0224f, 0.1791f, GLYPH_1_DATA},
    {22, 27, 0.0112f, 0.8060f, 0.0000f, 0.7239f, 1.0075f, 0.1791f, GLYPH_2_DATA},
    {22, 27, 0.0485f, 0.8619f, 0.0000f, 0.7239f, 1.0000f, 0.1791f, GLYPH_3_DATA},
    {21, 27, 0.0000f, 0.8060f, -0.0075f, 0.7164f, 1.0000f, 0.1791f, GLYPH_4_DATA},
    {23, 27, 0.0448f, 0.8657f, -0.0075f, 0.7836f, 1.0075f, 0.1791f, GLYPH_5_DATA},
    {20, 27, 0.0597f, 0.8619f, -0.0075f, 0.6567f, 1.0075f, 0.1791f, GLYPH_6_DATA},
    {23, 27, 0.0896f, 0.7687f, -0.0075f, 0.7985f, 0.9776f, 0.1791f, GLYPH_7_DATA},
    {22, 27, 0.0448f, 0.8657f, -0.0075f, 0.7239f, 1.0149f, 0.1791f, GLYPH_8_DATA},
    {20, 27, 0.1493f, 0.8657f, 0.0000f, 0.6269f, 0.9851f, 0.1791f, GLYPH_9_DATA},
    {30, 30, 0.0000f, 0.0000f, -0.0821f, 1.1269f, 1.1418f, 0.1791f, GLYPH_R_DATA},
}};
constexpr int RUNNER_IDX = 10;

struct SamplePoint {
    int16_t dx;
    int16_t dy;
    uint8_t expect; // 1 = White, 2 = Black
};

struct ScaledTemplate {
    std::vector<SamplePoint> samples;
    int whiteCount = 0;
    int blackCount = 0;
    int lsbPx = 0;
    int advPx = 0;
    int dyPx = 0;
};

struct SpeedReading {
    int speed = -1;          // 0..99, or -1 if unreadable
    float confidence = 0.0f; // 0.0..1.0 combined balanced W/B agreement
    float d1Score = 0.0f;
    float d2Score = 0.0f;
    float runnerScore = 0.0f;
    int digits = 0;          // 1 or 2 (0 if unreadable)
};

struct CalibrationResult {
    bool ok = false;
    int originX = 0;         // Screen/buffer X of text origin
    int originY = 0;         // Screen/buffer Y of digit white-core top
    float digitH = 0.0f;     // Detected white-core height of '0' in pixels
    float zeroScore = 0.0f;
    float runnerScore = 0.0f;
    // Recommended tight capture strip relative to the full screen/window for BitBlt:
    int stripX = 0;
    int stripY = 0;
    int stripW = 0;
    int stripH = 0;
};

// Pixel classifier tolerant of mild HDR tone-mapping and Windows Night Light shifts.
inline bool isWhitePixel(uint8_t r, uint8_t g, uint8_t b) {
    int lum = (r * 77 + g * 150 + b * 29) >> 8;
    int mx = std::max({(int)r, (int)g, (int)b});
    int mn = std::min({(int)r, (int)g, (int)b});
    int sat = mx - mn;
    // Standard crisp white OR warm Night-Light shifted white (R >= G >= B, bright)
    if (lum >= 190 && sat <= 55) return true;
    if (lum >= 185 && mn >= 135 && r >= g && g >= b && sat <= 95) return true;
    return false;
}

inline bool isBlackPixel(uint8_t r, uint8_t g, uint8_t b) {
    int lum = (r * 77 + g * 150 + b * 29) >> 8;
    int mx = std::max({(int)r, (int)g, (int)b});
    return (lum <= 65 && mx <= 88);
}

class SpeedometerScanner {
public:
    bool isCalibrated() const { return calibrated_; }
    const CalibrationResult& calibration() const { return cal_; }

    // Manually set calibration (e.g., loaded from config) and precompute scaled templates for height H.
    void setCalibration(int originX, int originY, float digitH) {
        cal_.ok = true;
        cal_.originX = originX;
        cal_.originY = originY;
        cal_.digitH = digitH;
        // Strip covers 2 wide digits + runner icon + generous outline & jitter margins
        cal_.stripX = static_cast<int>(std::floor(originX - 0.35f * digitH));
        cal_.stripY = static_cast<int>(std::floor(originY - 0.35f * digitH));
        cal_.stripW = static_cast<int>(std::ceil(4.75f * digitH));
        cal_.stripH = static_cast<int>(std::ceil(1.75f * digitH));
        rebuildScaledTemplates(digitH);
        calibrated_ = true;
    }

    // [F5] Auto-calibration: scan a BGRA32 buffer (either the full screen or a bottom-left ROI)
    // while standing still at 0 speed. Searches for the '0' + RUNNER icon pair at any scale >= 8px.
    // roiOffsetX/Y are added to the returned screen coordinates if you pass a cropped ROI.
    CalibrationResult calibrateFromZero(
        const uint8_t* bgra, int width, int height, int strideBytes,
        int roiOffsetX = 0, int roiOffsetY = 0,
        float minDigitH = 8.0f, float maxDigitH = 220.0f)
    {
        CalibrationResult best;
        if (!bgra || width <= 0 || height <= 0) return best;

        // 1. Build binary white mask and extract connected components via fast BFS
        std::vector<uint8_t> wmask(static_cast<size_t>(width) * height, 0);
        for (int y = 0; y < height; ++y) {
            const uint8_t* row = bgra + static_cast<size_t>(y) * strideBytes;
            uint8_t* dst = wmask.data() + static_cast<size_t>(y) * width;
            for (int x = 0; x < width; ++x) {
                uint8_t b = row[x * 4 + 0];
                uint8_t g = row[x * 4 + 1];
                uint8_t r = row[x * 4 + 2];
                if (isWhitePixel(r, g, b)) dst[x] = 1;
            }
        }

        struct Blob { int x0, y0, x1, y1, w, h, area; };
        std::vector<Blob> blobs;
        std::vector<uint8_t> visited(static_cast<size_t>(width) * height, 0);
        std::vector<int> q;
        q.reserve(1024);

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                int idx = y * width + x;
                if (!wmask[idx] || visited[idx]) continue;
                q.clear();
                q.push_back(idx);
                visited[idx] = 1;
                int x0 = x, x1 = x, y0 = y, y1 = y;
                size_t head = 0;
                while (head < q.size()) {
                    int cur = q[head++];
                    int cx = cur % width;
                    int cy = cur / width;
                    if (cx < x0) x0 = cx;
                    if (cx > x1) x1 = cx;
                    if (cy < y0) y0 = cy;
                    if (cy > y1) y1 = cy;
                    for (int dy = -1; dy <= 1; ++dy) {
                        int ny = cy + dy;
                        if (ny < 0 || ny >= height) continue;
                        for (int dx = -1; dx <= 1; ++dx) {
                            int nx = cx + dx;
                            if (nx < 0 || nx >= width) continue;
                            int nidx = ny * width + nx;
                            if (wmask[nidx] && !visited[nidx]) {
                                visited[nidx] = 1;
                                q.push_back(nidx);
                            }
                        }
                    }
                }
                int bw = x1 - x0 + 1;
                int bh = y1 - y0 + 1;
                int area = static_cast<int>(q.size());
                if (bh >= static_cast<int>(minDigitH) && bh <= static_cast<int>(maxDigitH * 1.3f) && area >= 15) {
                    blobs.push_back({x0, y0, x1, y1, bw, bh, area});
                }
            }
        }

        // 2. Test plausible (Zero, Runner) pairs by geometric ratio first, then 3-state template score
        float bestCombined = 0.0f;
        for (size_t i = 0; i < blobs.size(); ++i) {
            const auto& z = blobs[i];
            float H = static_cast<float>(z.h);
            if (H < minDigitH || H > maxDigitH) continue;
            float zAspect = static_cast<float>(z.w) / H;
            if (zAspect < 0.50f || zAspect > 1.00f) continue;

            for (size_t j = 0; j < blobs.size(); ++j) {
                if (i == j) continue;
                const auto& r = blobs[j];
                float dx = static_cast<float>(r.x0 - z.x0);
                // Expected runner_x - zero_x = (adv[0] + gap - lsb[0]) * H ≈ 1.87 * H
                if (dx < 1.25f * H || dx > 2.55f * H) continue;
                float expectedRy = z.y0 + MASTER_TEMPLATES[RUNNER_IDX].dyNorm * H;
                if (std::fabs(static_cast<float>(r.y0) - expectedRy) > 0.35f * H) continue;
                float rwRatio = static_cast<float>(r.w) / H;
                float rhRatio = static_cast<float>(r.h) / H;
                if (rwRatio < 0.80f || rwRatio > 1.50f || rhRatio < 0.82f || rhRatio > 1.50f) continue;

                // Score '0' and 'R' templates at this exact scale H
                ScaledTemplate tZero = buildScaledTemplate(MASTER_TEMPLATES[0], H);
                ScaledTemplate tRun  = buildScaledTemplate(MASTER_TEMPLATES[RUNNER_IDX], H);
                int jRad = std::max(1, static_cast<int>(std::round(0.08f * H)));
                float sZero = bestScoreInWindow(bgra, width, height, strideBytes, tZero, z.x0, z.y0, jRad, jRad);
                float sRun  = bestScoreInWindow(bgra, width, height, strideBytes, tRun,  r.x0, r.y0, jRad, jRad);
                float combined = 0.5f * (sZero + sRun);

                if (sZero >= 0.68f && sRun >= 0.70f && combined > bestCombined) {
                    bestCombined = combined;
                    int origX = z.x0 - static_cast<int>(std::round(MASTER_TEMPLATES[0].lsbNorm * H));
                    int origY = z.y0;
                    best.ok = true;
                    best.originX = origX + roiOffsetX;
                    best.originY = origY + roiOffsetY;
                    best.digitH = H;
                    best.zeroScore = sZero;
                    best.runnerScore = sRun;
                }
            }
        }

        if (best.ok) {
            setCalibration(best.originX, best.originY, best.digitH);
            cal_.zeroScore = best.zeroScore;
            cal_.runnerScore = best.runnerScore;
            return cal_;
        }
        return best;
    }

    // Read current speed from a BGRA32 buffer (either full screen or the calibrated strip).
    // Pass bufOriginX = cal().stripX, bufOriginY = cal().stripY when capturing just the tight strip;
    // pass 0, 0 when passing a full-frame buffer.
    SpeedReading readSpeed(
        const uint8_t* bgra, int width, int height, int strideBytes,
        int bufOriginX = 0, int bufOriginY = 0,
        float minGlyphScore = 0.72f, float minRunnerScore = 0.75f) const
    {
        SpeedReading out;
        if (!calibrated_ || !bgra || width <= 0 || height <= 0) return out;

        const float H = cal_.digitH;
        const int ox = cal_.originX - bufOriginX;
        const int oy = cal_.originY - bufOriginY;

        const int jxD1 = std::max(1, static_cast<int>(std::round(0.08f * H)));
        const int jy   = std::max(1, static_cast<int>(std::round(0.07f * H)));
        const int jxD2 = std::max(2, static_cast<int>(std::round(0.11f * H)));
        const int jxR  = std::max(2, static_cast<int>(std::round(0.18f * H)));
        const int gapPx = static_cast<int>(std::round(RUNNER_GAP_NORM * H));

        // 1. Score all 10 digits at position 1 and keep top 2 candidates
        struct Cand { int digit; float score; int bestX; };
        std::array<Cand, 10> d1Cands;
        for (int d = 0; d < 10; ++d) {
            int cx = ox + scaled_[d].lsbPx;
            int cy = oy + scaled_[d].dyPx;
            int bx = cx;
            float sc = bestScoreInWindow(bgra, width, height, strideBytes, scaled_[d], cx, cy, jxD1, jy, &bx);
            d1Cands[d] = {d, sc, bx};
        }
        std::sort(d1Cands.begin(), d1Cands.end(), [](const Cand& a, const Cand& b) {
            return a.score > b.score;
        });

        // 2. Jointly evaluate 1-digit and 2-digit hypotheses for the top 2 d1 candidates
        float bestJoint = -1.0f;
        const int numTry = (d1Cands[1].score >= minGlyphScore * 0.90f) ? 2 : 1;

        for (int c = 0; c < numTry; ++c) {
            int d1 = d1Cands[c].digit;
            float s1 = d1Cands[c].score;
            if (s1 < minGlyphScore) continue;

            // Fine-tune local origin X from where d1 actually snapped
            int adjOx = d1Cands[c].bestX - scaled_[d1].lsbPx;

            // Hypothesis A: 1-digit speed ([d1] + [RUNNER])
            {
                int rx = adjOx + scaled_[d1].advPx + gapPx;
                int ry = oy + scaled_[RUNNER_IDX].dyPx;
                float sRun = bestScoreInWindow(bgra, width, height, strideBytes, scaled_[RUNNER_IDX], rx, ry, jxR, jy);
                if (sRun >= minRunnerScore) {
                    float joint = 0.5f * (s1 + sRun);
                    if (joint > bestJoint) {
                        bestJoint = joint;
                        out.speed = d1;
                        out.confidence = joint;
                        out.d1Score = s1;
                        out.d2Score = 0.0f;
                        out.runnerScore = sRun;
                        out.digits = 1;
                    }
                }
            }

            // Hypothesis B: 2-digit speed ([d1] + [d2] + [RUNNER]), only when d1 != 0
            if (d1 != 0) {
                int bestD2 = -1;
                float bestS2 = -1.0f;
                int bestD2X = 0;
                for (int d2 = 0; d2 < 10; ++d2) {
                    int cx = adjOx + scaled_[d1].advPx + scaled_[d2].lsbPx;
                    int cy = oy + scaled_[d2].dyPx;
                    int bx = cx;
                    float sc = bestScoreInWindow(bgra, width, height, strideBytes, scaled_[d2], cx, cy, jxD2, jy, &bx);
                    if (sc > bestS2) {
                        bestS2 = sc;
                        bestD2 = d2;
                        bestD2X = bx;
                    }
                }
                if (bestD2 >= 0 && bestS2 >= minGlyphScore) {
                    int adjAfterD1 = bestD2X - scaled_[bestD2].lsbPx;
                    int rx = adjAfterD1 + scaled_[bestD2].advPx + gapPx;
                    int ry = oy + scaled_[RUNNER_IDX].dyPx;
                    float sRun = bestScoreInWindow(bgra, width, height, strideBytes, scaled_[RUNNER_IDX], rx, ry, jxR, jy);
                    if (sRun >= minRunnerScore) {
                        float joint = (s1 + bestS2 + sRun) / 3.0f;
                        if (joint > bestJoint) {
                            bestJoint = joint;
                            out.speed = d1 * 10 + bestD2;
                            out.confidence = joint;
                            out.d1Score = s1;
                            out.d2Score = bestS2;
                            out.runnerScore = sRun;
                            out.digits = 2;
                        }
                    }
                }
            }
        }

        return out;
    }

private:
    bool calibrated_ = false;
    CalibrationResult cal_;
    std::array<ScaledTemplate, 11> scaled_;

    static ScaledTemplate buildScaledTemplate(const MasterTemplate& mt, float H) {
        ScaledTemplate st;
        st.lsbPx = static_cast<int>(std::round(mt.lsbNorm * H));
        st.advPx = static_cast<int>(std::round(mt.advNorm * H));
        st.dyPx  = static_cast<int>(std::round(mt.dyNorm * H));

        float totalW = (mt.wNorm + 2.0f * mt.padNorm) * H;
        float totalH = (mt.hNorm + 2.0f * mt.padNorm) * H;
        int padPx = static_cast<int>(std::round(mt.padNorm * H));
        int outW = std::max(4, static_cast<int>(std::round(totalW)));
        int outH = std::max(4, static_cast<int>(std::round(totalH)));

        // Cap sample density on very large/zoomed displays so scoring stays O(1) microseconds!
        int step = std::max(1, static_cast<int>(std::floor(H / 26.0f)));

        for (int y = 0; y < outH; y += step) {
            float gy0 = (static_cast<float>(y) / outH) * mt.gridH;
            float gy1 = (static_cast<float>(y + 1) / outH) * mt.gridH;
            int iy0 = std::clamp(static_cast<int>(std::floor(gy0)), 0, mt.gridH - 1);
            int iy1 = std::clamp(static_cast<int>(std::ceil(gy1)) - 1, iy0, mt.gridH - 1);

            for (int x = 0; x < outW; x += step) {
                float gx0 = (static_cast<float>(x) / outW) * mt.gridW;
                float gx1 = (static_cast<float>(x + 1) / outW) * mt.gridW;
                int ix0 = std::clamp(static_cast<int>(std::floor(gx0)), 0, mt.gridW - 1);
                int ix1 = std::clamp(static_cast<int>(std::ceil(gx1)) - 1, ix0, mt.gridW - 1);

                int cntW = 0, cntB = 0, cntAll = 0;
                for (int my = iy0; my <= iy1; ++my) {
                    const char* row = mt.rows + my * mt.gridW;
                    for (int mx = ix0; mx <= ix1; ++mx) {
                        char c = row[mx];
                        if (c == 'W') ++cntW;
                        else if (c == 'B') ++cntB;
                        ++cntAll;
                    }
                }
                // Only emit pure interior W or pure outline B samples (drops mixed AA seams)
                if (cntW == cntAll) {
                    st.samples.push_back({static_cast<int16_t>(x - padPx), static_cast<int16_t>(y - padPx), 1});
                    ++st.whiteCount;
                } else if (cntB == cntAll) {
                    st.samples.push_back({static_cast<int16_t>(x - padPx), static_cast<int16_t>(y - padPx), 2});
                    ++st.blackCount;
                }
            }
        }
        return st;
    }

    void rebuildScaledTemplates(float H) {
        for (int i = 0; i < 11; ++i) {
            scaled_[i] = buildScaledTemplate(MASTER_TEMPLATES[i], H);
        }
    }

    static float scoreAt(
        const uint8_t* bgra, int width, int height, int strideBytes,
        const ScaledTemplate& tmpl, int baseX, int baseY)
    {
        if (tmpl.whiteCount == 0 || tmpl.blackCount == 0) return 0.0f;
        int wHits = 0, bHits = 0;
        for (const auto& s : tmpl.samples) {
            int px = baseX + s.dx;
            int py = baseY + s.dy;
            if (px < 0 || py < 0 || px >= width || py >= height) continue;
            const uint8_t* p = bgra + static_cast<size_t>(py) * strideBytes + px * 4;
            if (s.expect == 1) {
                if (isWhitePixel(p[2], p[1], p[0])) ++wHits;
            } else {
                if (isBlackPixel(p[2], p[1], p[0])) ++bHits;
            }
        }
        // Balanced 50/50 weighting prevents white walls or black shadows from biasing wider glyphs
        float wAcc = static_cast<float>(wHits) / static_cast<float>(tmpl.whiteCount);
        float bAcc = static_cast<float>(bHits) / static_cast<float>(tmpl.blackCount);
        return 0.5f * (wAcc + bAcc);
    }

    static float bestScoreInWindow(
        const uint8_t* bgra, int width, int height, int strideBytes,
        const ScaledTemplate& tmpl, int cx, int cy, int rx, int ry, int* outBestX = nullptr)
    {
        float best = -1.0f;
        int bestX = cx;
        // Stride search coarsely on huge zoomed images (>40px tall) for speed, 1px on normal resolutions
        int step = (rx > 4) ? 2 : 1;
        for (int dy = -ry; dy <= ry; dy += step) {
            for (int dx = -rx; dx <= rx; dx += step) {
                float sc = scoreAt(bgra, width, height, strideBytes, tmpl, cx + dx, cy + dy);
                if (sc > best) {
                    best = sc;
                    bestX = cx + dx;
                }
            }
        }
        if (outBestX) *outBestX = bestX;
        return best;
    }
};


// ============================================================================
// Top-Center "classic" Banner Template Scanner (works for both "classic" &
// "infinite classic", immune to glow tint, sky/clouds, and windowed/fullscreen shifts)
// ============================================================================
struct BannerCalibResult {
    bool  ok = false;
    int   x = 0;
    int   y = 0;
    int   tmplH = 0;
    float score = 0.0f;
};

inline bool isBannerWhitePixel(uint8_t r, uint8_t g, uint8_t b) {
    int lum = (r * 77 + g * 150 + b * 29) >> 8;
    int mx = std::max({(int)r, (int)g, (int)b});
    int mn = std::min({(int)r, (int)g, (int)b});
    return (lum >= 160 && (mx - mn) <= 85);
}

inline bool isBannerBlackPixel(uint8_t r, uint8_t g, uint8_t b) {
    int lum = (r * 77 + g * 150 + b * 29) >> 8;
    int mx = std::max({(int)r, (int)g, (int)b});
    return (lum <= 90 && mx <= 125);
}

class ClassicBannerScanner {
public:
    static constexpr int MASTER_W = 53;
    static constexpr int MASTER_H = 13;
    static constexpr const char* CLASSIC_GRID[MASTER_H] = {
        "            .                           .            ",
        "           #.                           .#           ",
        "    ..     #.    ...      ..      ...   . .     ..   ",
        "  . ## .   #.  . ### .  . ## .  . ###.  .     . ##.  ",
        " . ####    #.   #####. .#####    ## ##. .#   .#####. ",
        "  # .. .   #. .##.. #. .# ..#   ##.. #. .#  . #  . . ",
        " ##.       #.  #    #. .##  ..  .## ..  .#  .##      ",
        ".#         #.. #.   #.  . ###.    ### . .#  .#       ",
        ".##.  ..   #.. #.   #. .... #  .....##. .#  .#    .. ",
        " ## .. #.  #.  # .. #.  #...#  .##.. #. .#  .##...##.",
        " .##### .  #. .######. .#####    #####. .#   .#####  ",
        "  .    .    .  .     .  .   .    .   .  .     .   .  ",
        "                   .                                 "
    };

    // Consensus 55x13 ASCII template for the word "infinite" directly to the left of "classic"
    static constexpr int INF_W = 55;
    static constexpr int INF_H = 13;
    static constexpr const char* INFINITE_GRID[INF_H] = {
        "                    .                                  ",
        "                 #                                     ",
        "  .   .  .    .# .. . .   .  .    . . .. #..     .     ",
        " #.  #  ##    ####  .   .#   # .     .######.    ##.   ",
        " #.  # ####   ####   #  .######    # .######.  #####.  ",
        " #   ## ..#    #     #  .###..##   #   . #.  .##.. ##. ",
        " #.  ##. .#    #     #  .##    #.  #   . #.   #   ##   ",
        " #.  #   .#    #     #  .##    #.  #   . #.   #### .   ",
        " #.  #    #    #     #  .#     #.  #   . #.   ## .     ",
        " #.  #    #    #     #  .#     #.  #   . #.  .## ..    ",
        " #   #    #    #     #  .#     #.  #   . #.   .#####   ",
        "  . . .       .     .   .       .   .  .       .   .   ",
        "                                                       "
    };

    bool isCalibrated() const { return calibrated_; }
    int  lastX() const { return lastX_; }
    int  lastY() const { return lastY_; }
    int  templateHeight() const { return tmplH_; }

    // Top-center strip covering both "classic" & "infinite classic" in windowed or fullscreen
    static void computeBannerStrip(int winW, int winH, int& outX, int& outY, int& outW, int& outH) {
        outX = static_cast<int>(winW * 0.30);
        outY = 0;
        outW = std::max(80, static_cast<int>(winW * 0.40));
        outH = std::max(40, static_cast<int>(winH * 0.16));
    }

    void setCalibration(int x, int y, int tmplH) {
        if (tmplH < 8) return;
        lastX_ = x;
        lastY_ = y;
        buildScaled(tmplH);
        calibrated_ = true;
    }

    void ensureEstimatedScale(int winH) {
        if (calibrated_ && tmplH_ >= 8) return;
        int estH = std::clamp(static_cast<int>(std::lround(winH * (13.0 / 576.0))), 10, 44);
        if (estH != tmplH_) buildScaled(estH);
    }

    // In "classic", the word sits dead-center (offset ~ 0.0 * bannerH).
    // In "infinite classic", "infinite " shifts "classic" right by ~ +2.4 * bannerH.
    bool isInfiniteClassicPosition(int winW) const {
        if (!calibrated_ || tmplH_ < 8 || tmplW_ < 16 || winW <= 0) return false;
        double centerX = static_cast<double>(lastX_) + static_cast<double>(tmplW_) * 0.5;
        double offsetNorm = (centerX - static_cast<double>(winW) * 0.5) / static_cast<double>(tmplH_);
        return offsetNorm > 1.15;
    }

    // Reads the area directly to the left of the matched "classic" banner to check whether
    // the word "infinite" is printed there. Completely independent of the countdown clock below,
    // so dimming the timer with the commands list NEVER misclassifies the gamemode!
    bool isInfinitePrefixVisible(
        const uint8_t* stripBgra, int stripW, int stripH, int strideBytes,
        int stripOriginX, int stripOriginY, float* outScore = nullptr) const
    {
        if (outScore) *outScore = 0.0f;
        if (!calibrated_ || !stripBgra || tmplH_ < 8 || infTmpl_.whiteCount == 0 || infTmpl_.blackCount == 0) {
            return false;
        }
        // In "infinite classic", "infinite" begins ~4.69 * bannerH left of "classic" at the same Y
        int classicLocalX = lastX_ - stripOriginX;
        int classicLocalY = lastY_ - stripOriginY;
        int estX = classicLocalX - static_cast<int>(std::lround(tmplH_ * 4.69));
        int padX = std::max(6, static_cast<int>(std::lround(tmplH_ * 0.70)));
        int padY = std::max(3, static_cast<int>(std::lround(tmplH_ * 0.25)));

        int rx0 = std::max(0, estX - padX);
        int ry0 = std::max(0, classicLocalY - padY);
        int rx1 = std::min(stripW, estX + infTmplW_ + padX);
        int ry1 = std::min(stripH, classicLocalY + tmplH_ + padY);
        if (rx1 - rx0 < infTmplW_ || ry1 - ry0 < tmplH_) return false;

        int fx = 0, fy = 0;
        float wa = 0.0f, ba = 0.0f;
        float sc = findBestInRectFor(
            stripBgra, stripW, stripH, strideBytes,
            infTmpl_, infTmplW_, tmplH_,
            rx0, ry0, rx1, ry1, fx, fy, wa, ba, 0);
        if (outScore) *outScore = sc;
        return (sc >= 0.60f && wa >= 0.56f && ba >= 0.45f);
    }

    // Definitive top-banner mode check: true if the top text reads "infinite classic",
    // false if it reads normal "classic". Immune to dimmed countdown timers!
    bool isInfiniteClassicBanner(
        const uint8_t* stripBgra, int stripW, int stripH, int strideBytes,
        int stripOriginX, int stripOriginY, int winW, float* outInfScore = nullptr) const
    {
        bool infText = isInfinitePrefixVisible(stripBgra, stripW, stripH, strideBytes, stripOriginX, stripOriginY, outInfScore);
        if (infText) return true;
        return isInfiniteClassicPosition(winW);
    }

    BannerCalibResult calibrateFromSnapshot(const uint8_t* bgra, int winW, int winH, int strideBytes) {
        BannerCalibResult res{};
        if (!bgra || winW < 200 || winH < 120) return res;

        int sx, sy, sw, sh;
        computeBannerStrip(winW, winH, sx, sy, sw, sh);

        int estH = std::clamp(static_cast<int>(std::lround(winH * (13.0 / 576.0))), 10, 44);
        int minH = std::max(9, static_cast<int>(std::lround(estH * 0.72)));
        int maxH = std::min(56, static_cast<int>(std::lround(estH * 1.32)));

        float bestScore = -1.0f;
        int bestH = estH, bestX = 0, bestY = 0;
        for (int h = minH; h <= maxH; h += 2) {
            buildScaled(h);
            int fx = 0, fy = 0;
            float wa = 0.0f, ba = 0.0f;
            float sc = findBestInRectFor(bgra, winW, winH, strideBytes, tmpl_, tmplW_, tmplH_, sx, sy, sx + sw, sy + sh, fx, fy, wa, ba, 0);
            if (sc > bestScore && wa >= 0.58f && ba >= 0.48f) {
                bestScore = sc; bestH = h; bestX = fx; bestY = fy;
            }
        }
        for (int h = std::max(9, bestH - 1); h <= std::min(56, bestH + 1); ++h) {
            buildScaled(h);
            int fx = 0, fy = 0;
            float wa = 0.0f, ba = 0.0f;
            float sc = findBestInRectFor(bgra, winW, winH, strideBytes, tmpl_, tmplW_, tmplH_, sx, sy, sx + sw, sy + sh, fx, fy, wa, ba, 0);
            if (sc > bestScore && wa >= 0.58f && ba >= 0.48f) {
                bestScore = sc; bestH = h; bestX = fx; bestY = fy;
            }
        }

        if (bestScore >= 0.62f) {
            buildScaled(bestH);
            lastX_ = bestX;
            lastY_ = bestY;
            calibrated_ = true;
            res.ok = true;
            res.x = bestX;
            res.y = bestY;
            res.tmplH = bestH;
            res.score = bestScore;
        }
        return res;
    }

    bool isClassicVisible(
        const uint8_t* stripBgra, int stripW, int stripH, int strideBytes,
        int stripOriginX, int stripOriginY, int winH, float* outScore = nullptr)
    {
        if (!stripBgra || stripW <= 0 || stripH <= 0) return false;
        ensureEstimatedScale(winH);
        if (tmpl_.whiteCount == 0 || tmpl_.blackCount == 0) return false;

        int lx = lastX_ - stripOriginX;
        int ly = lastY_ - stripOriginY;
        float wa = 0.0f, ba = 0.0f;

        if (calibrated_ && lx >= -5 && ly >= -5 && lx + tmplW_ <= stripW + 5 && ly + tmplH_ <= stripH + 5) {
            int fx = lx, fy = ly;
            float sc = findBestInRectFor(
                stripBgra, stripW, stripH, strideBytes,
                tmpl_, tmplW_, tmplH_,
                std::max(0, lx - 5), std::max(0, ly - 5),
                std::min(stripW, lx + tmplW_ + 5), std::min(stripH, ly + tmplH_ + 5),
                fx, fy, wa, ba, 1);
            if (sc >= 0.62f && wa >= 0.58f && ba >= 0.48f) {
                lastX_ = stripOriginX + fx;
                lastY_ = stripOriginY + fy;
                if (outScore) *outScore = sc;
                return true;
            }
        }

        int fx = 0, fy = 0;
        float sc = findBestInRectFor(stripBgra, stripW, stripH, strideBytes, tmpl_, tmplW_, tmplH_, 0, 0, stripW, stripH, fx, fy, wa, ba, 0);
        if (outScore) *outScore = sc;
        if (sc >= 0.62f && wa >= 0.58f && ba >= 0.48f) {
            lastX_ = stripOriginX + fx;
            lastY_ = stripOriginY + fy;
            calibrated_ = true;
            return true;
        }
        return false;
    }

private:
    bool calibrated_ = false;
    int lastX_ = 0, lastY_ = 0;
    int tmplW_ = 0, infTmplW_ = 0, tmplH_ = 0;
    ScaledTemplate tmpl_;
    ScaledTemplate infTmpl_;

    static void buildGridScaled(
        const char* const* grid, int gridW, int gridH, int outH,
        int& outW, ScaledTemplate& outTmpl)
    {
        outW = std::max(16, static_cast<int>(std::lround(outH * (static_cast<double>(gridW) / gridH))));
        outTmpl.samples.clear();
        outTmpl.whiteCount = 0;
        outTmpl.blackCount = 0;

        int step = std::max(1, outH / 16);
        for (int y = 0; y < outH; y += step) {
            int iy0 = std::clamp(static_cast<int>(std::floor((static_cast<double>(y) / outH) * gridH)), 0, gridH - 1);
            int iy1 = std::clamp(static_cast<int>(std::ceil((static_cast<double>(y + 1) / outH) * gridH)) - 1, iy0, gridH - 1);
            for (int x = 0; x < outW; x += step) {
                int ix0 = std::clamp(static_cast<int>(std::floor((static_cast<double>(x) / outW) * gridW)), 0, gridW - 1);
                int ix1 = std::clamp(static_cast<int>(std::ceil((static_cast<double>(x + 1) / outW) * gridW)) - 1, ix0, gridW - 1);
                int wCnt = 0, bCnt = 0, tot = 0;
                for (int gy = iy0; gy <= iy1; ++gy) {
                    for (int gx = ix0; gx <= ix1; ++gx) {
                        char c = grid[gy][gx];
                        if (c == '#') ++wCnt;
                        else if (c == '.') ++bCnt;
                        ++tot;
                    }
                }
                if (wCnt * 2 >= tot && wCnt > bCnt) {
                    outTmpl.samples.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y), 1});
                    ++outTmpl.whiteCount;
                } else if (bCnt * 2 >= tot && bCnt > wCnt) {
                    outTmpl.samples.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y), 0});
                    ++outTmpl.blackCount;
                }
            }
        }
    }

    void buildScaled(int outH) {
        tmplH_ = outH;
        buildGridScaled(CLASSIC_GRID, MASTER_W, MASTER_H, outH, tmplW_, tmpl_);
        buildGridScaled(INFINITE_GRID, INF_W, INF_H, outH, infTmplW_, infTmpl_);
    }

    static float scoreAtFor(
        const uint8_t* bgra, int w, int h, int strideBytes,
        const ScaledTemplate& t, int tw, int th, int bx, int by,
        float& outWa, float& outBa)
    {
        if (bx < 0 || by < 0 || bx + tw > w || by + th > h) { outWa = outBa = 0.0f; return 0.0f; }
        int wHits = 0, bHits = 0;
        for (const auto& s : t.samples) {
            const uint8_t* p = bgra + static_cast<size_t>(by + s.dy) * strideBytes + (bx + s.dx) * 4;
            if (s.expect == 1) {
                if (isBannerWhitePixel(p[2], p[1], p[0])) ++wHits;
            } else {
                if (isBannerBlackPixel(p[2], p[1], p[0])) ++bHits;
            }
        }
        outWa = static_cast<float>(wHits) / static_cast<float>(t.whiteCount);
        outBa = static_cast<float>(bHits) / static_cast<float>(t.blackCount);
        return std::sqrt(outWa * outBa);
    }

    static float findBestInRectFor(
        const uint8_t* bgra, int w, int h, int strideBytes,
        const ScaledTemplate& t, int tw, int th,
        int rx0, int ry0, int rx1, int ry1,
        int& outBestX, int& outBestY, float& outWa, float& outBa, int forcedStep)
    {
        int xMax = std::min(rx1, w) - tw;
        int yMax = std::min(ry1, h) - th;
        if (xMax < rx0 || yMax < ry0) { outWa = outBa = 0.0f; return 0.0f; }

        int stepX = (forcedStep > 0) ? forcedStep : ((th < 18) ? 1 : 2);
        int stepY = (forcedStep > 0) ? forcedStep : ((th < 22) ? 1 : 2);

        float best = -1.0f, bWa = 0.0f, bBa = 0.0f;
        int bx = rx0, by = ry0;

        for (int y = ry0; y <= yMax; y += stepY) {
            for (int x = rx0; x <= xMax; x += stepX) {
                float wa = 0.0f, ba = 0.0f;
                float sc = scoreAtFor(bgra, w, h, strideBytes, t, tw, th, x, y, wa, ba);
                if (sc > best) { best = sc; bx = x; by = y; bWa = wa; bBa = ba; }
            }
        }

        if (stepX > 1 || stepY > 1) {
            int cx0 = std::max(rx0, bx - stepX), cx1 = std::min(xMax, bx + stepX);
            int cy0 = std::max(ry0, by - stepY), cy1 = std::min(yMax, by + stepY);
            for (int y = cy0; y <= cy1; ++y) {
                for (int x = cx0; x <= cx1; ++x) {
                    float wa = 0.0f, ba = 0.0f;
                    float sc = scoreAtFor(bgra, w, h, strideBytes, t, tw, th, x, y, wa, ba);
                    if (sc > best) { best = sc; bx = x; by = y; bWa = wa; bBa = ba; }
                }
            }
        }

        outBestX = bx; outBestY = by; outWa = bWa; outBa = bBa;
        return best;
    }
};

// Tracks sustained speed violations (>40) while exempting TWO legitimate physics cases:
//   1. Fast burst deceleration (e.g., roll / fallswing cooling down at >= 10 units/sec).
//   2. Smooth monotonic speed acceleration (linear OR curved — e.g., sliding down ramps or lakes,
//      where speed climbs continuously at >= 10 units/sec with low curve error and no flat holds
//      or jagged vault spikes). Uses a 5-point median filter to resist 1-2 frame digit misreads
//      (such as '48' briefly reading as '43') without smoothing away vault staircases or holds.
//      Flat >40 holds, slow drift, and jagged vault/speed-stacking staircases are FLAGGED.
class SpeedLimitTracker {
public:
    int speedCap = 40;
    float sustainSeconds = 0.75f;
    float unreadableGraceSeconds = 0.15f;
    float decayMultiplier = 2.0f;        // Drain rate when speed <= speedCap
    float burstDecayMultiplier = 1.5f;   // Drain rate during exempt burst decel / smooth slide accel
    float decelBurstThreshold = 10.0f;   // Units/sec deceleration treated as legal burst decay
    float decelWindowSeconds = 0.25f;    // Rolling regression window for fast decel check
    float minSlopeSpanSeconds = 0.14f;   // Minimum span before evaluating decel slope
    float accelWindowSeconds = 0.34f;    // Rolling window for smooth ramp/lake slide acceleration
    float minAccelSpanSeconds = 0.16f;   // Minimum span before evaluating slide acceleration
    float minAccelSlope = 10.0f;         // Minimum smooth upward slope (units/sec)
    float minAccelGain = 3.0f;           // Minimum net upward speed gain across window
    float maxAccelFlatSec = 0.16f;       // Max flat hold allowed inside a smooth slide window
    float maxAccelRmse = 0.95f;          // Smoothness residual cap against linear/quadratic fit
    float penaltyInitialSeconds = 30.0f; // Instant time lost when a violation triggers
    float penaltyPerSecond = 5.0f;       // Extra seconds lost per second spent still in violation

    void reset() {
        elapsedSec_ = 0.0f;
        samples_.clear();
        overTimer_ = 0.0f;
        unreadableTimer_ = 0.0f;
        inViolationEpisode_ = false;
        violationCount_ = 0;
        penaltySeconds_ = 0.0;
    }

    // Call every frame with delta time in seconds and latest SpeedReading.
    // Returns true on the exact tick a NEW violation episode is triggered.
    bool update(float dtSeconds, const SpeedReading& reading) {
        elapsedSec_ += dtSeconds;
        bool newViolation = false;

        if (reading.speed < 0) {
            unreadableTimer_ += dtSeconds;
            if (unreadableTimer_ > unreadableGraceSeconds) {
                overTimer_ = std::max(0.0f, overTimer_ - dtSeconds * decayMultiplier);
                if (overTimer_ <= 0.0f) inViolationEpisode_ = false;
            }
            return false;
        }

        unreadableTimer_ = 0.0f;
        samples_.push_back({elapsedSec_, static_cast<float>(reading.speed)});
        float keepWin = std::max(decelWindowSeconds, accelWindowSeconds) + 0.08f;
        float cutoff = elapsedSec_ - keepWin;
        while (samples_.size() > 5 && samples_.front().t < cutoff) {
            samples_.erase(samples_.begin());
        }

        std::vector<Sample> smoothed = buildMedianSmoothed();

        float decelRate = 0.0f;
        bool burstDecelerating = (computeDecelRate(smoothed, decelRate) && decelRate >= decelBurstThreshold);
        bool smoothSlideAccel  = (!burstDecelerating) && isSmoothMonotonicAccel(smoothed);

        if (reading.speed > speedCap) {
            if (burstDecelerating || smoothSlideAccel) {
                // Exempt: legal burst deceleration OR smooth ramp/lake slide acceleration.
                overTimer_ = std::max(0.0f, overTimer_ - dtSeconds * burstDecayMultiplier);
                if (overTimer_ <= 0.0f) inViolationEpisode_ = false;
            } else {
                if (!inViolationEpisode_) {
                    overTimer_ += dtSeconds;
                    if (overTimer_ >= sustainSeconds) {
                        float overshoot = overTimer_ - sustainSeconds;
                        overTimer_ = sustainSeconds;
                        inViolationEpisode_ = true;
                        ++violationCount_;
                        penaltySeconds_ += static_cast<double>(penaltyInitialSeconds);
                        if (overshoot > 0.0f) {
                            penaltySeconds_ += static_cast<double>(overshoot) * penaltyPerSecond;
                        }
                        newViolation = true;
                    }
                } else {
                    overTimer_ = sustainSeconds;
                    penaltySeconds_ += static_cast<double>(dtSeconds) * penaltyPerSecond;
                }
            }
        } else {
            overTimer_ = std::max(0.0f, overTimer_ - dtSeconds * decayMultiplier);
            if (overTimer_ <= 0.0f) {
                inViolationEpisode_ = false;
            }
        }
        return newViolation;
    }

    int violationCount() const { return violationCount_; }
    double penaltySeconds() const { return penaltySeconds_; }
    int64_t penaltyMs() const { return static_cast<int64_t>(std::llround(penaltySeconds_ * 1000.0)); }

private:
    struct Sample { float t; float speed; };

    // 5-point median filter on interior points (3-point near edges): rejects 1-2 frame digit
    // misreads (e.g., '48' briefly reading as '43') without hiding vault staircases or holds.
    std::vector<Sample> buildMedianSmoothed() const {
        const size_t n = samples_.size();
        std::vector<Sample> out(n);
        float tmp[5];
        for (size_t i = 0; i < n; ++i) {
            out[i].t = samples_[i].t;
            if (i >= 2 && i + 2 < n) {
                for (int k = 0; k < 5; ++k) tmp[k] = samples_[i + k - 2].speed;
                std::sort(tmp, tmp + 5);
                out[i].speed = tmp[2];
            } else if (i >= 1 && i + 1 < n) {
                tmp[0] = samples_[i - 1].speed;
                tmp[1] = samples_[i].speed;
                tmp[2] = samples_[i + 1].speed;
                std::sort(tmp, tmp + 3);
                out[i].speed = tmp[1];
            } else {
                out[i].speed = samples_[i].speed;
            }
        }
        return out;
    }

    bool computeDecelRate(const std::vector<Sample>& sm, float& outDecelUnitsPerSec) const {
        if (sm.size() < 3) return false;
        float minT = sm.back().t - decelWindowSeconds;
        size_t startIdx = 0;
        while (startIdx + 3 < sm.size() && sm[startIdx].t < minT) ++startIdx;
        size_t count = sm.size() - startIdx;
        if (count < 3) return false;

        float t0 = sm[startIdx].t;
        float span = sm.back().t - t0;
        if (span < minSlopeSpanSeconds) return false;

        double sumT = 0.0, sumY = 0.0;
        for (size_t i = startIdx; i < sm.size(); ++i) {
            sumT += static_cast<double>(sm[i].t - t0);
            sumY += static_cast<double>(sm[i].speed);
        }
        double n = static_cast<double>(count);
        double meanT = sumT / n;
        double meanY = sumY / n;

        double num = 0.0, den = 0.0;
        for (size_t i = startIdx; i < sm.size(); ++i) {
            double dt = static_cast<double>(sm[i].t - t0) - meanT;
            double dy = static_cast<double>(sm[i].speed) - meanY;
            num += dt * dy;
            den += dt * dt;
        }
        if (den < 1e-6) return false;

        double slope = num / den; // units/sec (negative when decelerating)
        outDecelUnitsPerSec = static_cast<float>(-slope);
        return true;
    }

    // Detects smooth, continuous monotonic acceleration (linear OR curved — ramp / lake slides)
    // while rejecting flat >40 holds, slow drift, and jagged vault/speed-stacking staircases.
    bool isSmoothMonotonicAccel(const std::vector<Sample>& sm) const {
        if (sm.size() < 5) return false;
        float minT = sm.back().t - accelWindowSeconds;
        size_t startIdx = 0;
        while (startIdx + 5 < sm.size() && sm[startIdx].t < minT) ++startIdx;
        const size_t n = sm.size() - startIdx;
        if (n < 5) return false;

        double t0 = sm[startIdx].t;
        double span = sm.back().t - t0;
        if (span < minAccelSpanSeconds) return false;

        double netGain = static_cast<double>(sm.back().speed - sm[startIdx].speed);
        if (netGain < minAccelGain) return false;

        // 1. Monotonicity, anti-spike, and max-flat-hold checks
        double maxHold = 0.0;
        double holdStart = 0.0;
        for (size_t i = startIdx + 1; i < sm.size(); ++i) {
            float dv = sm[i].speed - sm[i - 1].speed;
            if (dv < -1.0f || dv > 4.0f) return false;
            double relT = static_cast<double>(sm[i].t) - t0;
            if (dv > 0.0f) {
                if (relT - holdStart > maxHold) maxHold = relT - holdStart;
                holdStart = relT;
            }
        }
        if (span - holdStart > maxHold) maxHold = span - holdStart;
        if (maxHold > maxAccelFlatSec) return false;

        // 2. Linear regression slope & RMSE (covers linear ramp gravity slides cleanly)
        double s0 = static_cast<double>(n);
        double s1 = 0.0, s2 = 0.0, s3 = 0.0, s4 = 0.0;
        double sy = 0.0, sty = 0.0, st2y = 0.0;
        for (size_t i = startIdx; i < sm.size(); ++i) {
            double x = static_cast<double>(sm[i].t) - t0;
            double y = static_cast<double>(sm[i].speed);
            double x2 = x * x;
            s1 += x; s2 += x2; s3 += x2 * x; s4 += x2 * x2;
            sy += y; sty += x * y; st2y += x2 * y;
        }

        double mT = s1 / s0, mY = sy / s0;
        double linDen = s2 - s0 * mT * mT;
        if (linDen < 1e-9) return false;
        double linSlope = (sty - s0 * mT * mY) / linDen;
        if (linSlope < minAccelSlope) return false;
        double linInt = mY - linSlope * mT;

        double sseL = 0.0;
        for (size_t i = startIdx; i < sm.size(); ++i) {
            double x = static_cast<double>(sm[i].t) - t0;
            double dl = static_cast<double>(sm[i].speed) - (linInt + linSlope * x);
            sseL += dl * dl;
        }
        double rmseL = std::sqrt(sseL / s0);
        if (rmseL <= maxAccelRmse) return true;

        // 3. Fallback quadratic RMSE (covers strongly curved / exponential ramp ends too)
        double a[3][4] = {
            {s0, s1, s2, sy},
            {s1, s2, s3, sty},
            {s2, s3, s4, st2y}
        };
        for (int col = 0; col < 3; ++col) {
            int piv = col;
            for (int r = col + 1; r < 3; ++r) {
                if (std::fabs(a[r][col]) > std::fabs(a[piv][col])) piv = r;
            }
            if (std::fabs(a[piv][col]) < 1e-12) return false;
            if (piv != col) {
                for (int k = col; k < 4; ++k) std::swap(a[col][k], a[piv][k]);
            }
            double inv = 1.0 / a[col][col];
            for (int k = col; k < 4; ++k) a[col][k] *= inv;
            for (int r = 0; r < 3; ++r) {
                if (r == col) continue;
                double f = a[r][col];
                for (int k = col; k < 4; ++k) a[r][k] -= f * a[col][k];
            }
        }
        double c0 = a[0][3], c1 = a[1][3], c2 = a[2][3];
        if (c2 < -5.0) return false;

        double sseQ = 0.0;
        for (size_t i = startIdx; i < sm.size(); ++i) {
            double x = static_cast<double>(sm[i].t) - t0;
            double dq = static_cast<double>(sm[i].speed) - (c0 + c1 * x + c2 * x * x);
            sseQ += dq * dq;
        }
        double rmseQ = std::sqrt(sseQ / s0);
        return (rmseQ <= maxAccelRmse);
    }

    float elapsedSec_ = 0.0f;
    std::vector<Sample> samples_;
    float overTimer_ = 0.0f;
    float unreadableTimer_ = 0.0f;
    bool inViolationEpisode_ = false;
    int violationCount_ = 0;
    double penaltySeconds_ = 0.0;
};

#ifdef _WIN32
// Reusable zero-allocation Win32 BitBlt capture buffer for the tight speedometer strip.
class Win32StripCapturer {
public:
    ~Win32StripCapturer() { release(); }

    bool init(int w, int h) {
        release();
        w_ = w; h_ = h;
        HDC screenDC = GetDC(nullptr);
        memDC_ = CreateCompatibleDC(screenDC);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // Top-down BGRA32
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        dib_ = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels_), nullptr, 0);
        ReleaseDC(nullptr, screenDC);
        if (!dib_ || !pixels_) { release(); return false; }
        oldBmp_ = SelectObject(memDC_, dib_);
        return true;
    }

    bool capture(int screenX, int screenY) {
        if (!memDC_ || !pixels_) return false;
        HDC screenDC = GetDC(nullptr);
        BOOL ok = BitBlt(memDC_, 0, 0, w_, h_, screenDC, screenX, screenY, SRCCOPY);
        ReleaseDC(nullptr, screenDC);
        return ok != FALSE;
    }

    const uint8_t* data() const { return pixels_; }
    int width() const { return w_; }
    int height() const { return h_; }
    int stride() const { return w_ * 4; }

private:
    HDC memDC_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    uint8_t* pixels_ = nullptr;
    int w_ = 0, h_ = 0;

    void release() {
        if (memDC_ && oldBmp_) SelectObject(memDC_, oldBmp_);
        if (dib_) DeleteObject(dib_);
        if (memDC_) DeleteDC(memDC_);
        memDC_ = nullptr; dib_ = nullptr; oldBmp_ = nullptr; pixels_ = nullptr;
        w_ = h_ = 0;
    }
};
#endif

} // namespace utg_speed

