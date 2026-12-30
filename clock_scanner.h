#pragma once
// Top-center Timed Classic countdown reader ("time left: XXXs") built on the same
// white-core / black-outline ASCII template engine as SpeedometerScanner and ClassicBannerScanner.
// Reads directly from the already-captured top-center DXGI banner strip (zero extra GPU copies).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "speed_templates.h"

namespace utg_speed {

struct ClockReading {
    bool  isTimed = false; // true if valid "time left: XXXs" digits detected below "classic"
    int   seconds = -1;    // 0..999 if isTimed, else -1 ("time hidden" / Infinite Classic)
    float score   = 0.0f;
};

class ClassicClockScanner {
public:
    struct DigitMaster {
        int w;
        int h;
        const char* rows; // 'W' = white interior, 'B' = black outline, '.' = ignore
    };

    static constexpr std::array<DigitMaster, 10> CLOCK_DIGITS = {{
    {20, 30, "..........B...............BBBBBBBB...........BBB..W..BBB........BB.WWWWWWW.BB......BB.WWWWWWWWW.BB.....B.WWWW...WWWWBB....BBWWWWBBBBBWWW.BB...B.WWWBBB.BB.WWW.B..BBWWW.BB...BB.WW.BB.B.WWWBB.....B.WWWBBBB.WW.B......BBWWW.BBBWWW.B.......B.WW.BBBWWWBB.......B.WW.BB.WWWBB.......B.WW.BB.WW.BB.......B.WW.BB.WW.B........B.WW.BB.WW.B........B.WW.BB.WWWBB.......B.WW.BBBWWWBB......BBWWW.BBBWWW.B......B.WWWBBBB.WW.B.....BB.WW.BB.B.WWWBB....BBWWW.B..BBWWW.BB..BB.WW.BB...B.WWW.BBBB.WWW.B....BBWWWW...WWWW.BB.....BBWWWWWWWWW.BB......BBBWWWWWWW.BB........BBB..W..BBB...........BBBBBBBB...............BB........."},
    {14, 29, ".......BBBB.........BB.BB........BB.WBB.......BB.WWBB......BB.WWWBB.....BB.WWWWBB....BB.WWWWWBB...BB.WWWWWWBB...B.WWWWWWWBB...B.WW..WWWBB...BB..BBWWWBB....BBBBBWWWBB.....BBBBWWWBB.......B.WWWBB.......B.WWWBB.......B.WWWBB.......B.WWWBB.......B.WWWBB.......B.WWWBB.......B.WWWBB.......B.WWWBB.......B.WW.BB....BBBB.WW.BBBBBBB....WWW...BBBBWWWWWWWWWWBBB.WWWWWWWWWWBBB.WWWWWWWWW.B.BBBBBBBBBBBBB..BBBBBBBBBBB.."},
    {18, 28, ".....BBBBBBB..........BBB....BBB......BBB.WWWWWW.BB....BB.WWWWWWWWW.BB..BB.WWWWWWWWWWW.BB.B.WWWW.BBB..WWWBB.B.WWW.BBBBBBWWW.B.BB.WBBB....B.WW.B..BB.BB....BB.WW.B...BBB.....BBWWW.B..........BB.WWWBB.........BB.WWW.B........BBB.WWW.BB.......BB.WWWW.BB.......BB.WWWW.BB.......BB.WWWW.BB.......BB.WWWW.BB.......BB.WWW.BBB........B.WWW.BB.........BBWWW.BB..........B.WWW.B...........B.WWWBBBBBBBBBBBB.B.WWW...........BBB.WWWWWWWWWWWWWWBBB.WWWWWWWWWWWWW.B.B.WWWWWWWWWWWWW.B.BBBBBBBBBBBBBBBBB..BBBBBBBBBBBBBBB.."},
    {18, 30, "........BB............BBBBBBBBB........BBB..WW..BBB.....BB.WWWWWWWW.BB...BB.WWWWWWWWWW.BB.BB.WWWW....WWWWBB..B.WW..BBBB.WWW.B..BB..BBB..BB.WWWBB..BBBB.....B.WWWBB...BB.....BB.WWWBB.........BBBWWW.B......BBBBB.WWWWBB......B...WWWWW.BB......B.WWWWWW.BB.......B.WWWWWW.BB.......B.WWWWWWW.BB......BBBBB.WWWW.B.......BBBBBB.WWWBB...........BBWWW.B...BB......BBWWW.B.BBBBB......B.WW.BBB...BB....BBWWW.BB.WWW.BB..BB.WWWBBBBWWWW.BBBB.WWW.BBBB.WWWW....WWWW.B..BB.WWWWWWWWWW.BB...BB.WWWWWWWW.BB.....BBB..WW..BBB........BBBBBBBB.............BB........"},
    {20, 27, ".............B..B...............BB..B..............BB.W.B..............B.WW.B.............BB.WW.B............BB.WWW.B............B.WWWW.B...........BBWWWWW.B..........BB.WWWWW.B..........B.WWWWWW.B.........BB.WW..WW.B........BB.WWWB.WW.B........B.WWW.B.WW.B.......BBWWW.BB.WW.B......BB.WWWBBB.WW.B......B.WWW.BBB.WW.BBB...BBWWWW.....WW...BB.BB.WWWWWWWWWWWWWWBB.B.WWWWWWWWWWWWWW.B.BBWWWWWWWWWWWWWWW.B.BBBBBBBBBBBB.WW.BBB..BBBBBBBBBBB.WW.BB.............B.WW.B..............B.WW.B..............B.WW.B..............B...BB..............BBBBB...."},
    {19, 28, "..BBBBBBBBBBBBBBBB...B.............BB...B.WWWWWWWWWWWW.B...B.WWWWWWWWWWWWBB..BB.WWWWWWWWWWWWBB..BBWWW.BBBBBBBBBB...BBWWWBBBBBBBBBB....BBWWWBB...BBBB.....B.WWW.WWWWW..BB....B.WWWWWWWWWWW.BB...B.WWWWWWWWWWWW.B...B.WWWW.BBB.WWW.BB..B.WWW.BBBBB.WWW.B..BB...BB...BB.WW.BB..BBBBB.....B.WWWBB....B.......BBWWWBB............BBWWWBB...BB.......BBWWWBB.BBBBB......B.WWWBBBB...BB....BB.WW.B.B.WWWBBB..BB.WWW.B.BBWWWWBBBBB.WWW.BB.BB.WWWW....WWWWBB...BB.WWWWWWWWWW.BB....BB.WWWWWWWW.BB......BBB..WW..BBB.........BBBBBBBB..............BB........."},
    {18, 29, "..........BBB.............BBBBBB...........BBB.W.B..........BB.WWW.B.........BB.WWWWWBB.......BB.WWWW.BB.......BB.WWW.BBB.......BB.WWW.BBB........BBWWW.BBB........BB.WW.BBBBBBB.....B.WWW...W..BBB...BB.WWWWWWWWWW.BB..BBWWWWWWWWWWWW.BB.B.WWWWW....WWWW.B.B.WWW.BBBBBB.WWWBBB.WW.BBB...BBWWW.BB.WW.B.....BB.WW.BB.WW.B......B.WW.BB.WW.B......B.WW.BB.WW.B.....BB.WW.BB.WW.BB....BBWWWBBBBWWW.BB..BB.WWWBBBB.WWWBBBBB.WWW.B..B.WWWW....WWWWBB..BB.WWWWWWWWWW.B....BB.WWWWWWW.BBB.....BBB..WW..BBB.......BBBBBBBBB.............BB........"},
    {19, 28, "BBBBBBBBBBBBBBBBBBBB................BBB.WWWWWWWWWWWWWWWBBB.WWWWWWWWWWWWWW.B.B.WWWWWWWWWWWWWWBB.BBBBBBBBBBBBWWW.B...BBBBBBBBBB.WWWBB...........BBWWW.B............B.WWWBB...........BBWWW.BB...........B.WWWBB...........BBWWW.BB...........B.WWWBB...........BBWWW.BB...........B.WWWBB...........BB.WW.BB...........B.WWWBB...........BB.WW.BB...........B.WWWBB...........BB.WW.BB.......B...B.WWW.B........B..BB.WW.BB........B..B.WWW.B...........BB.WW.BB...........B.WWW.B............BB.W.BB.............BBBBB................BBB............"},
    {18, 30, "........BB.............BBBBBBBBB.......BBB..WW..BBB......BB.WWWWWWW.BB....BBWWWWWWWWWW.BB..BB.WWWW...WWWWBB..BBWWW.BBBB.WWW.B..B.WWWBB..BB.WW.B..B.WW.B....B.WWWBB.B.WWWBB..BB.WW.B..B.WWW.BBBB.WWW.B..BBWWWW..B.WWWWBB...B.WWWWWWWWWW.BB...BB.WWWWWWWW.BB....BB.WWWWWWWW.BB...BB.WWWWWWWWWW.BB..B.WWWW.BB.WWWW.B.BBWWWW.BBBB.WWWWBBB.WWW.BB..BB.WWW.BB.WWWBB....BBWWW.BB.WW.B.....BB.WW.BB.WW.B.....BBWWW.BB.WWWBBB..BB.WWWBBBBWWW.BBBBB.WWW.BBBB.WWWW....WWWW.B..BB.WWWWWWWWWW.BB...BB.WWWWWWWW.BB.....BBB..WW..BBB.......BBBBBBBBB.............BB........"},
    {18, 29, "........BB.............BBBBBBBB........BBB..W...BBB.....BB.WWWWWWWW.BB...BB.WWWWWWWWWW.B...BBWWWW....WWWWBB.BB.WWWBBBBB.WWW.B.BBWWW.BB..BB.WWWBBB.WW.BB....BBWWWBBB.WW.B......B.WW.BB.WW.B......B.WW.BB.WW.B......B.WW.BB.WW.B.....BB.WW.BB.WW.BB...BBB.WW.BBBWWW.BBBBB..WWWBBBB.WWW.....WWWWWBB.BBWWWWWWWWWWWW.B...BB.WWWWWWWWWW.B...BBB..WW...WWWBB.....BBBBBBBWWW.B.........BBB.WW.BB........BBB.WWWBB.......BBB..WWW.BB......BBB.WWWW.BB.......BBWWWWW.BB........BBWWW..BB..........B.W.BBB...........BBBBB..............BB..........."}
    }};

    ClockReading readClock(
        const uint8_t* stripBgra, int stripW, int stripH, int strideBytes,
        int stripOriginX, int stripOriginY,
        int bannerX, int bannerY, int bannerH)
    {
        ClockReading out{};
        if (!stripBgra || stripW <= 0 || stripH <= 0 || bannerH < 8) return out;

        int targetH = std::clamp(static_cast<int>(std::lround(bannerH * 1.21)), 12, 64);
        ensureScale(targetH);

        int classicCenterX = (bannerX - stripOriginX) + static_cast<int>(std::lround(bannerH * (53.0 / 13.0) * 0.5));
        int classicTopY    = bannerY - stripOriginY;

        int rx0 = std::max(0, classicCenterX + static_cast<int>(std::lround(bannerH * 0.25)));
        int rx1 = std::min(stripW, classicCenterX + static_cast<int>(std::lround(bannerH * 5.20)));
        int ryEst = classicTopY + static_cast<int>(std::lround(bannerH * 1.66));
        int ry0 = std::max(0, ryEst - static_cast<int>(std::lround(bannerH * 0.38)));
        int ry1 = std::min(stripH, ryEst + static_cast<int>(std::lround(bannerH * 0.38)));
        if (rx1 <= rx0 + 10 || ry1 <= ry0) return out;

        struct Hit { int x; int y; int digit; int w; float score; };
        std::vector<Hit> cands;

        for (int x = rx0; x < rx1; ++x) {
            float bestSc = 0.0f;
            int bestD = -1, bestY = ryEst;
            for (int y = ry0; y <= ry1; ++y) {
                for (int d = 0; d < 10; ++d) {
                    const auto& t = scaled_[d];
                    if (x + t.outW > stripW || y + t.outH > stripH) continue;
                    float sc = scoreDigit(stripBgra, stripW, stripH, strideBytes, t, x, y);
                    if (sc > bestSc) { bestSc = sc; bestD = d; bestY = y; }
                }
            }
            if (bestSc >= 0.70f && bestD >= 0) {
                cands.push_back({x, bestY, bestD, scaled_[bestD].outW, bestSc});
            }
        }

        if (cands.empty()) return out;

        std::sort(cands.begin(), cands.end(), [](const Hit& a, const Hit& b) { return a.score > b.score; });
        std::vector<Hit> chosen;
        for (const auto& h : cands) {
            bool ov = false;
            for (const auto& c : chosen) {
                int minSep = std::max(5, static_cast<int>(std::lround(std::min(h.w, c.w) * 0.72)));
                if (std::abs(h.x - c.x) < minSep) { ov = true; break; }
            }
            if (!ov) chosen.push_back(h);
            if (chosen.size() >= 5) break;
        }

        std::sort(chosen.begin(), chosen.end(), [](const Hit& a, const Hit& b) { return a.x < b.x; });

        int maxGap = std::max(10, static_cast<int>(std::lround(targetH * 0.98)));
        int maxDy  = std::max(3,  static_cast<int>(std::lround(targetH * 0.18)));

        std::vector<Hit> bestRun;
        float bestRunScore = -1.0f;
        for (size_t i = 0; i < chosen.size(); ++i) {
            std::vector<Hit> run = {chosen[i]};
            float sumSc = chosen[i].score;
            for (size_t j = i + 1; j < chosen.size(); ++j) {
                int dx = chosen[j].x - run.back().x;
                int dy = std::abs(chosen[j].y - run.back().y);
                if (dx <= maxGap && dy <= maxDy) {
                    run.push_back(chosen[j]);
                    sumSc += chosen[j].score;
                } else {
                    break;
                }
            }
            float avg = sumSc / static_cast<float>(run.size());
            float rank = avg + 0.08f * static_cast<float>(run.size());
            if (rank > bestRunScore) {
                bestRunScore = rank;
                bestRun = std::move(run);
            }
        }

        if (bestRun.empty()) return out;
        float avgSc = 0.0f;
        int val = 0;
        for (const auto& h : bestRun) {
            val = val * 10 + h.digit;
            avgSc += h.score;
        }
        avgSc /= static_cast<float>(bestRun.size());

        float minReq = (bestRun.size() == 1) ? 0.85f : 0.75f;
        if (avgSc < minReq) return out;

        out.isTimed = true;
        out.seconds = val;
        out.score   = avgSc;
        return out;
    }

private:
    struct ScaledDigit {
        int outW = 0, outH = 0;
        int whiteCount = 0, blackCount = 0;
        std::vector<SamplePoint> samples;
    };

    int builtH_ = 0;
    std::array<ScaledDigit, 10> scaled_{};

    void ensureScale(int targetH) {
        if (builtH_ == targetH) return;
        builtH_ = targetH;
        int step = std::max(1, targetH / 22);
        for (int d = 0; d < 10; ++d) {
            const auto& m = CLOCK_DIGITS[d];
            ScaledDigit sd;
            sd.outH = targetH;
            sd.outW = std::max(6, static_cast<int>(std::lround(targetH * (static_cast<double>(m.w) / m.h))));
            for (int y = 0; y < sd.outH; y += step) {
                int iy0 = std::clamp(static_cast<int>(std::floor((static_cast<double>(y) / sd.outH) * m.h)), 0, m.h - 1);
                int iy1 = std::clamp(static_cast<int>(std::ceil((static_cast<double>(y + 1) / sd.outH) * m.h)) - 1, iy0, m.h - 1);
                for (int x = 0; x < sd.outW; x += step) {
                    int ix0 = std::clamp(static_cast<int>(std::floor((static_cast<double>(x) / sd.outW) * m.w)), 0, m.w - 1);
                    int ix1 = std::clamp(static_cast<int>(std::ceil((static_cast<double>(x + 1) / sd.outW) * m.w)) - 1, ix0, m.w - 1);
                    int wCnt = 0, bCnt = 0, tot = 0;
                    for (int gy = iy0; gy <= iy1; ++gy) {
                        for (int gx = ix0; gx <= ix1; ++gx) {
                            char c = m.rows[gy * m.w + gx];
                            if (c == 'W') ++wCnt;
                            else if (c == 'B') ++bCnt;
                            ++tot;
                        }
                    }
                    if (wCnt * 2 >= tot && wCnt > bCnt) {
                        sd.samples.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y), 1});
                        ++sd.whiteCount;
                    } else if (bCnt * 2 >= tot && bCnt > wCnt) {
                        sd.samples.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y), 0});
                        ++sd.blackCount;
                    }
                }
            }
            scaled_[d] = std::move(sd);
        }
    }

    static float scoreDigit(
        const uint8_t* bgra, int w, int h, int strideBytes,
        const ScaledDigit& sd, int bx, int by)
    {
        if (sd.whiteCount == 0 || sd.blackCount == 0) return 0.0f;
        int wh = 0, bh = 0;
        for (const auto& s : sd.samples) {
            int px = bx + s.dx, py = by + s.dy;
            if (px < 0 || py < 0 || px >= w || py >= h) continue;
            const uint8_t* p = bgra + static_cast<size_t>(py) * strideBytes + px * 4;
            if (s.expect == 1) {
                if (isBannerWhitePixel(p[2], p[1], p[0])) ++wh;
            } else {
                if (isBannerBlackPixel(p[2], p[1], p[0])) ++bh;
            }
        }
        float wa = static_cast<float>(wh) / static_cast<float>(sd.whiteCount);
        float ba = static_cast<float>(bh) / static_cast<float>(sd.blackCount);
        return std::sqrt(wa * ba);
    }
};

} // namespace utg_speed
