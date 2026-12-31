#pragma once
// Shared rendering primitives, easing curves, UTG bitmap-font renderer, and Win32 layered
// window helpers used by both FavorOverlay and SummaryOverlay.

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "utg_font.h"

namespace utg_speed {

// --- Easing & Signed-Distance Math ---

inline float easeOutQuart(float t) {
    float c = std::clamp(t, 0.0f, 1.0f);
    float u = 1.0f - c;
    return 1.0f - u * u * u * u;
}

inline float easeOutCubic(float t) {
    float c = std::clamp(t, 0.0f, 1.0f);
    float u = 1.0f - c;
    return 1.0f - u * u * u;
}

inline float easeInOutCubic(float t) {
    float c = std::clamp(t, 0.0f, 1.0f);
    return (c < 0.5f) ? (4.0f * c * c * c) : (1.0f - std::pow(-2.0f * c + 2.0f, 3.0f) * 0.5f);
}

inline float sdRoundRect(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float qx = std::fabs(px - cx) - (hx - r);
    float qy = std::fabs(py - cy) - (hy - r);
    float ox = std::max(qx, 0.0f);
    float oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

inline float sdSegment(float px, float py, float ax, float ay, float bx, float by) {
    float pax = px - ax, pay = py - ay;
    float bax = bx - ax, bay = by - ay;
    float h = std::clamp((pax * bax + pay * bay) / (bax * bax + bay * bay + 1e-6f), 0.0f, 1.0f);
    float dx = pax - bax * h, dy = pay - bay * h;
    return std::sqrt(dx * dx + dy * dy);
}

inline float smoothBand(float u, float lo, float hi) {
    return std::clamp(u - lo + 0.5f, 0.0f, 1.0f) * std::clamp(hi - u + 0.5f, 0.0f, 1.0f);
}

inline uint8_t clampByte(float v) {
    return static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(v)), 0, 255));
}

// --- Premultiplied BGRA32 Pixel Helpers ---

inline void blendPremul(uint8_t* dst, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) return;
    uint32_t sr = (static_cast<uint32_t>(r) * a + 127) / 255;
    uint32_t sg = (static_cast<uint32_t>(g) * a + 127) / 255;
    uint32_t sb = (static_cast<uint32_t>(b) * a + 127) / 255;
    uint32_t invA = 255 - a;
    dst[0] = static_cast<uint8_t>(std::min<uint32_t>(255, sb + (dst[0] * invA + 127) / 255));
    dst[1] = static_cast<uint8_t>(std::min<uint32_t>(255, sg + (dst[1] * invA + 127) / 255));
    dst[2] = static_cast<uint8_t>(std::min<uint32_t>(255, sr + (dst[2] * invA + 127) / 255));
    dst[3] = static_cast<uint8_t>(std::min<uint32_t>(255, a  + (dst[3] * invA + 127) / 255));
}

inline void setPremul(uint8_t* dst, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    dst[0] = static_cast<uint8_t>((static_cast<uint32_t>(b) * a + 127) / 255);
    dst[1] = static_cast<uint8_t>((static_cast<uint32_t>(g) * a + 127) / 255);
    dst[2] = static_cast<uint8_t>((static_cast<uint32_t>(r) * a + 127) / 255);
    dst[3] = a;
}

// --- Embedded UTG Bitmap Font Differential Renderer ---

inline std::string formatDiffTenths(int tenths) {
    char buf[32];
    int absT = std::abs(tenths);
    int whole = absT / 10;
    int frac  = absT % 10;
    if (tenths > 0)      std::snprintf(buf, sizeof(buf), "+%d.%ds", whole, frac);
    else if (tenths < 0) std::snprintf(buf, sizeof(buf), "-%d.%ds", whole, frac);
    else                 std::snprintf(buf, sizeof(buf), "0.0s");
    return std::string(buf);
}

inline int glyphKerning(char cur, char nxt) {
    if (cur == '.' || nxt == '.') return -2;
    if (cur == '+' || cur == '-' || nxt == 's') return 0;
    return -1;
}

inline void drawUtgDiffText(
    uint8_t* dstBuf, int bufW, int bufH,
    const std::string& text, int topY, int dxOffset, int pad,
    uint8_t fillR, uint8_t fillG, uint8_t fillB,
    uint8_t outR, uint8_t outG, uint8_t outB,
    float outlineRadius, float alphaScale = 1.0f)
{
    if (!dstBuf || alphaScale <= 0.01f) return;

    std::vector<const UtgGlyph*> glyphs;
    glyphs.reserve(text.size());
    for (char ch : text) {
        const UtgGlyph* g = findUtgGlyph(ch);
        if (g) glyphs.push_back(g);
    }
    if (glyphs.empty()) return;

    int totalW = pad * 2;
    for (size_t i = 0; i < glyphs.size(); ++i) {
        totalW += glyphs[i]->width;
        if (i + 1 < glyphs.size()) totalW += glyphKerning(glyphs[i]->ch, glyphs[i + 1]->ch);
    }
    int totalH = UTG_FONT_H + pad * 2;
    if (totalW <= 0 || totalH <= 0) return;

    std::vector<uint8_t> mask(static_cast<size_t>(totalW) * totalH, 0);
    int cx = pad;
    for (size_t i = 0; i < glyphs.size(); ++i) {
        const UtgGlyph* g = glyphs[i];
        for (int y = 0; y < UTG_FONT_H; ++y) {
            const uint8_t* srcRow = g->alpha + static_cast<size_t>(y) * g->width;
            uint8_t* dstRow = mask.data() + static_cast<size_t>(pad + y) * totalW;
            for (int x = 0; x < g->width; ++x) {
                int dx = cx + x;
                if (dx >= 0 && dx < totalW && srcRow[x] > dstRow[dx]) dstRow[dx] = srcRow[x];
            }
        }
        if (i + 1 < glyphs.size()) cx += g->width + glyphKerning(g->ch, glyphs[i + 1]->ch);
    }

    struct KTap { int dx, dy; float w; };
    std::vector<KTap> kTaps;
    int rCeil = static_cast<int>(std::ceil(outlineRadius + 0.5f));
    for (int dy = -rCeil; dy <= rCeil; ++dy) {
        for (int dx = -rCeil; dx <= rCeil; ++dx) {
            float d = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
            float w = std::clamp(outlineRadius + 0.5f - d, 0.0f, 1.0f);
            if (w > 0.01f) kTaps.push_back({dx, dy, w});
        }
    }

    int dstX0 = (bufW - totalW) / 2 + dxOffset;
    for (int y = 0; y < totalH; ++y) {
        int oy = topY + y;
        if (oy < 0 || oy >= bufH) continue;
        uint8_t* outRow = dstBuf + static_cast<size_t>(oy) * bufW * 4;
        for (int x = 0; x < totalW; ++x) {
            int ox = dstX0 + x;
            if (ox < 0 || ox >= bufW) continue;

            float maxOut = 0.0f;
            for (const auto& t : kTaps) {
                int sx = x - t.dx, sy = y - t.dy;
                if (sx >= 0 && sx < totalW && sy >= 0 && sy < totalH) {
                    float v = mask[static_cast<size_t>(sy) * totalW + sx] * t.w;
                    if (v > maxOut) maxOut = v;
                }
            }
            if (maxOut > 1.0f) {
                blendPremul(outRow + ox * 4, outR, outG, outB, clampByte(maxOut * 0.92f * alphaScale));
            }

            uint8_t m = mask[static_cast<size_t>(y) * totalW + x];
            if (m > 0) {
                blendPremul(outRow + ox * 4, fillR, fillG, fillB, clampByte(static_cast<float>(m) * 0.98f * alphaScale));
            }
        }
    }
}

// --- Win32 Click-Through Layered Window Helpers ---

inline LRESULT CALLBACK overlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcA(hwnd, msg, wp, lp);
}

inline HWND createClickThroughOverlayWindow(const char* className, const char* title, int w, int h) {
    HINSTANCE hInst = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = overlayWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = className;
    RegisterClassExA(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
                    WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    return CreateWindowExA(exStyle, className, title, WS_POPUP, 0, 0, w, h, nullptr, nullptr, hInst, nullptr);
}

inline bool createTopDownDibPair(
    int w, int h,
    HDC& outMemDC, HBITMAP& outDib, HGDIOBJ& outOldBmp, uint8_t*& outPixels,
    HDC& outTextDC, HBITMAP& outTextDib, HGDIOBJ& outOldTextBmp, uint8_t*& outTextPixels)
{
    HDC screenDC = GetDC(nullptr);
    outMemDC  = CreateCompatibleDC(screenDC);
    outTextDC = CreateCompatibleDC(screenDC);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // Top-down BGRA32
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    outDib     = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&outPixels), nullptr, 0);
    outTextDib = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&outTextPixels), nullptr, 0);
    ReleaseDC(nullptr, screenDC);

    if (!outMemDC || !outTextDC || !outDib || !outTextDib || !outPixels || !outTextPixels) {
        return false;
    }
    outOldBmp     = SelectObject(outMemDC, outDib);
    outOldTextBmp = SelectObject(outTextDC, outTextDib);
    return true;
}

inline void pumpOverlayMessages(HWND hwnd) {
    if (!hwnd) return;
    MSG msg{};
    while (PeekMessageA(&msg, hwnd, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

inline void presentLayeredWindow(HWND hwnd, HDC memDC, int screenX, int screenY, int w, int h) {
    POINT ptDst{screenX, screenY};
    SIZE  sz{w, h};
    POINT ptSrc{0, 0};
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;

    HDC screenDC = GetDC(nullptr);
    UpdateLayeredWindow(hwnd, screenDC, &ptDst, &sz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, screenDC);
}


// --- Zero-Dependency PNG Saver & Windows Clipboard Image Export ---

inline uint32_t pngCrc32(const uint8_t* data, size_t len) {
    static uint32_t table[256] = {};
    static bool init = false;
    if (!init) {
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[n] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

inline void pngAppendBE32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

inline void pngAppendChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    pngAppendBE32(out, static_cast<uint32_t>(len));
    size_t typePos = out.size();
    out.insert(out.end(), type, type + 4);
    if (len > 0 && data) out.insert(out.end(), data, data + len);
    uint32_t crc = pngCrc32(out.data() + typePos, 4 + len);
    pngAppendBE32(out, crc);
}

// Saves a straight-alpha RGBA32 image as a valid PNG file (uncompressed DEFLATE stored blocks,
// zero external libraries needed). Input is premultiplied BGRA32.
inline bool savePremulBgraAsPng(const std::string& path, const uint8_t* bgra, int w, int h) {
    if (!bgra || w <= 0 || h <= 0) return false;

    // Build raw filtered scanlines: [filter=0][R,G,B,A]...
    const size_t rawRowBytes = 1 + static_cast<size_t>(w) * 4;
    std::vector<uint8_t> raw(rawRowBytes * static_cast<size_t>(h), 0);
    for (int y = 0; y < h; ++y) {
        uint8_t* dst = raw.data() + static_cast<size_t>(y) * rawRowBytes;
        dst[0] = 0; // Filter type 0 (None)
        const uint8_t* src = bgra + static_cast<size_t>(y) * w * 4;
        for (int x = 0; x < w; ++x) {
            uint8_t b = src[x * 4 + 0];
            uint8_t g = src[x * 4 + 1];
            uint8_t r = src[x * 4 + 2];
            uint8_t a = src[x * 4 + 3];
            if (a > 0 && a < 255) {
                r = static_cast<uint8_t>(std::min<uint32_t>(255, (static_cast<uint32_t>(r) * 255 + a / 2) / a));
                g = static_cast<uint8_t>(std::min<uint32_t>(255, (static_cast<uint32_t>(g) * 255 + a / 2) / a));
                b = static_cast<uint8_t>(std::min<uint32_t>(255, (static_cast<uint32_t>(b) * 255 + a / 2) / a));
            }
            dst[1 + x * 4 + 0] = r;
            dst[1 + x * 4 + 1] = g;
            dst[1 + x * 4 + 2] = b;
            dst[1 + x * 4 + 3] = a;
        }
    }

    // Wrap raw scanlines in valid zlib stream (CMF=0x78, FLG=0x01, stored blocks, Adler-32)
    std::vector<uint8_t> zlib;
    zlib.reserve(raw.size() + 64);
    zlib.push_back(0x78);
    zlib.push_back(0x01);

    size_t pos = 0;
    while (pos < raw.size()) {
        size_t chunk = std::min<size_t>(65535, raw.size() - pos);
        bool isFinal = (pos + chunk >= raw.size());
        zlib.push_back(isFinal ? 0x01 : 0x00);
        uint16_t len16 = static_cast<uint16_t>(chunk);
        uint16_t nlen16 = static_cast<uint16_t>(~len16);
        zlib.push_back(static_cast<uint8_t>(len16 & 0xFF));
        zlib.push_back(static_cast<uint8_t>((len16 >> 8) & 0xFF));
        zlib.push_back(static_cast<uint8_t>(nlen16 & 0xFF));
        zlib.push_back(static_cast<uint8_t>((nlen16 >> 8) & 0xFF));
        zlib.insert(zlib.end(), raw.begin() + pos, raw.begin() + pos + chunk);
        pos += chunk;
    }

    uint32_t s1 = 1, s2 = 0;
    for (uint8_t byte : raw) {
        s1 = (s1 + byte) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    pngAppendBE32(zlib, (s2 << 16) | s1);

    // Assemble PNG file
    std::vector<uint8_t> png;
    static constexpr uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), sig, sig + 8);

    std::vector<uint8_t> ihdr;
    pngAppendBE32(ihdr, static_cast<uint32_t>(w));
    pngAppendBE32(ihdr, static_cast<uint32_t>(h));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // color type RGBA
    ihdr.push_back(0); // compression
    ihdr.push_back(0); // filter
    ihdr.push_back(0); // interlace
    pngAppendChunk(png, "IHDR", ihdr.data(), ihdr.size());
    pngAppendChunk(png, "IDAT", zlib.data(), zlib.size());
    pngAppendChunk(png, "IEND", nullptr, 0);

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return out.good();
}

// Copies premultiplied BGRA32 image onto Windows clipboard as CF_DIB (composited over a clean dark
// slate backdrop so Ctrl+V into Discord/chat has crisp shadows and zero black-alpha fringes).
inline bool copyPremulBgraToClipboard(const uint8_t* bgra, int w, int h,
                                      uint8_t bgR = 24, uint8_t bgG = 27, uint8_t bgB = 34)
{
    if (!bgra || w <= 0 || h <= 0) return false;
    const size_t imgBytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
    const size_t totalBytes = sizeof(BITMAPINFOHEADER) + imgBytes;

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, totalBytes);
    if (!hMem) return false;
    uint8_t* mem = static_cast<uint8_t*>(GlobalLock(hMem));
    if (!mem) { GlobalFree(hMem); return false; }

    BITMAPINFOHEADER bih{};
    bih.biSize = sizeof(BITMAPINFOHEADER);
    bih.biWidth = w;
    bih.biHeight = h; // Positive = bottom-up DIB (standard CF_DIB format)
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;
    std::memcpy(mem, &bih, sizeof(bih));

    uint8_t* dstPixels = mem + sizeof(bih);
    for (int y = 0; y < h; ++y) {
        const uint8_t* srcRow = bgra + static_cast<size_t>(h - 1 - y) * w * 4;
        uint8_t* dstRow = dstPixels + static_cast<size_t>(y) * w * 4;
        for (int x = 0; x < w; ++x) {
            uint8_t sb = srcRow[x * 4 + 0];
            uint8_t sg = srcRow[x * 4 + 1];
            uint8_t sr = srcRow[x * 4 + 2];
            uint8_t sa = srcRow[x * 4 + 3];
            uint32_t invA = 255 - sa;
            dstRow[x * 4 + 0] = static_cast<uint8_t>(std::min<uint32_t>(255, sb + (bgB * invA + 127) / 255));
            dstRow[x * 4 + 1] = static_cast<uint8_t>(std::min<uint32_t>(255, sg + (bgG * invA + 127) / 255));
            dstRow[x * 4 + 2] = static_cast<uint8_t>(std::min<uint32_t>(255, sr + (bgR * invA + 127) / 255));
            dstRow[x * 4 + 3] = 255;
        }
    }
    GlobalUnlock(hMem);

    if (!OpenClipboard(nullptr)) { GlobalFree(hMem); return false; }
    EmptyClipboard();
    if (!SetClipboardData(CF_DIB, hMem)) {
        CloseClipboard();
        GlobalFree(hMem);
        return false;
    }
    CloseClipboard();
    return true;
}

// Copies a plain ASCII/UTF-8 string to the Windows clipboard (CF_TEXT) for one-click bot pasting.
inline bool copyTextToClipboard(const std::string& text) {
    if (text.empty()) return false;
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (!hMem) return false;
    void* ptr = GlobalLock(hMem);
    if (!ptr) { GlobalFree(hMem); return false; }
    std::memcpy(ptr, text.c_str(), text.size() + 1);
    GlobalUnlock(hMem);

    if (!OpenClipboard(nullptr)) { GlobalFree(hMem); return false; }
    EmptyClipboard();
    if (!SetClipboardData(CF_TEXT, hMem)) {
        CloseClipboard();
        GlobalFree(hMem);
        return false;
    }
    CloseClipboard();
    return true;
}


// --- TrueType font family name reader + Roblox ComicNeue-Angular-Bold.ttf auto-loader ---

inline uint16_t readBE16(const uint8_t* p) {
return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}
inline uint32_t readBE32(const uint8_t* p) {
return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
   (static_cast<uint32_t>(p[2]) << 8)  |  static_cast<uint32_t>(p[3]);
}

inline std::string readTtfFamilyName(const std::string& path) {
std::ifstream f(path, std::ios::binary);
if (!f) return "";
std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
if (buf.size() < 12) return "";

uint16_t numTables = readBE16(buf.data() + 4);
if (buf.size() < 12u + numTables * 16u) return "";

uint32_t nameOff = 0, nameLen = 0;
for (uint16_t i = 0; i < numTables; ++i) {
const uint8_t* entry = buf.data() + 12 + i * 16;
if (std::memcmp(entry, "name", 4) == 0) {
nameOff = readBE32(entry + 8);
nameLen = readBE32(entry + 12);
break;
}
}
if (nameOff == 0 || nameOff + 6 > buf.size() || nameOff + nameLen > buf.size()) return "";

const uint8_t* nt = buf.data() + nameOff;
uint16_t count = readBE16(nt + 2);
uint16_t strOff = readBE16(nt + 4);
if (nameOff + 6u + count * 12u > buf.size()) return "";

std::string macFallback;
for (uint16_t i = 0; i < count; ++i) {
const uint8_t* rec = nt + 6 + i * 12;
uint16_t platId = readBE16(rec + 0);
uint16_t nameId = readBE16(rec + 6);
uint16_t len= readBE16(rec + 8);
uint16_t off= readBE16(rec + 10);
if (nameId != 1) continue;
size_t absOff = static_cast<size_t>(nameOff) + strOff + off;
if (absOff + len > buf.size()) continue;

if (platId == 3 && len >= 2 && (len % 2 == 0)) {
// Windows UTF-16BE -> ASCII family name
std::string out;
for (size_t k = 0; k < len; k += 2) {
uint16_t ch = readBE16(buf.data() + absOff + k);
if (ch >= 32 && ch < 127) out.push_back(static_cast<char>(ch));
}
if (!out.empty()) return out;
} else if (platId == 1 && len > 0 && macFallback.empty()) {
std::string out(reinterpret_cast<const char*>(buf.data() + absOff), len);
if (!out.empty()) macFallback = out;
}
}
return macFallback;
}

inline std::string findRobloxComicNeuePath() {
std::vector<std::string> roots;
auto addEnvRoot = [&](const char* envVar, const char* suffix) {
char buf[512] = {0};
DWORD n = GetEnvironmentVariableA(envVar, buf, static_cast<DWORD>(sizeof(buf)));
if (n > 0 && n < sizeof(buf)) {
roots.push_back(std::string(buf) + suffix);
}
};
addEnvRoot("LOCALAPPDATA", "\\Roblox\\Versions");
addEnvRoot("LOCALAPPDATA", "\\Bloxstrap\\Versions");
addEnvRoot("LOCALAPPDATA", "\\Fishstrap\\Versions");
addEnvRoot("ProgramFiles(x86)", "\\Roblox\\Versions");
addEnvRoot("ProgramFiles", "\\Roblox\\Versions");

for (const auto& root : roots) {
WIN32_FIND_DATAA fd{};
HANDLE hFind = FindFirstFileA((root + "\\*").c_str(), &fd);
if (hFind == INVALID_HANDLE_VALUE) continue;
do {
if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.') {
std::string candidate = root + "\\" + fd.cFileName + "\\content\\fonts\\ComicNeue-Angular-Bold.ttf";
DWORD attr = GetFileAttributesA(candidate.c_str());
if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
FindClose(hFind);
return candidate;
}
}
} while (FindNextFileA(hFind, &fd));
FindClose(hFind);
}
return "";
}

inline std::string loadRobloxUtgFont(std::string& outLoadedPath) {
    outLoadedPath.clear();
    std::string ttfPath = findRobloxComicNeuePath();
    if (!ttfPath.empty()) {
        if (AddFontResourceExA(ttfPath.c_str(), FR_PRIVATE, nullptr) > 0) {
            outLoadedPath = ttfPath;
            std::string fam = readTtfFamilyName(ttfPath);
            if (!fam.empty()) return fam;
            return "Comic Neue Angular";
        }
    }
    return "Comic Sans MS";
}

// Loads Roblox's ComicNeue-Angular-Bold.ttf once per process and unregisters cleanly on exit.
inline const std::string& sharedUtgFontFace() {
    struct FontGuard {
        std::string face;
        std::string path;
        FontGuard() { face = loadRobloxUtgFont(path); }
        ~FontGuard() {
            if (!path.empty()) RemoveFontResourceExA(path.c_str(), FR_PRIVATE, nullptr);
        }
    };
    static FontGuard guard;
    return guard.face;
}


inline void drawRoundRectBuf(
    uint8_t* buf, int bufW, int bufH,
    float x0, float y0, float x1, float y1, float rad,
    bool doFill, uint8_t fR, uint8_t fG, uint8_t fB, uint8_t fA,
    float borderW, uint8_t bR, uint8_t bG, uint8_t bB, uint8_t bA)
{
    float cx = 0.5f * (x0 + x1), cy = 0.5f * (y0 + y1);
    float hx = 0.5f * (x1 - x0), hy = 0.5f * (y1 - y0);
    int ix0 = std::max(0, static_cast<int>(std::floor(x0 - 2.0f)));
    int iy0 = std::max(0, static_cast<int>(std::floor(y0 - 2.0f)));
    int ix1 = std::min(bufW, static_cast<int>(std::ceil(x1 + 2.0f)));
    int iy1 = std::min(bufH, static_cast<int>(std::ceil(y1 + 2.0f)));

    // Fast-path interior bounds (well clear of border & rounded corners -> skips sdRoundRect sqrt!)
    float inset = std::max(rad, borderW) + 2.0f;
    int inX0 = std::clamp(static_cast<int>(std::ceil(x0 + inset)), ix0, ix1);
    int inX1 = std::clamp(static_cast<int>(std::floor(x1 - inset)), inX0, ix1);
    int inY0 = std::clamp(static_cast<int>(std::ceil(y0 + borderW + 2.0f)), iy0, iy1);
    int inY1 = std::clamp(static_cast<int>(std::floor(y1 - borderW - 2.0f)), inY0, iy1);

    for (int y = iy0; y < iy1; ++y) {
        float py = y + 0.5f;
        uint8_t* row = buf + static_cast<size_t>(y) * bufW * 4;
        bool inYBand = (y >= inY0 && y < inY1 && inX1 > inX0);

        auto evalEdge = [&](int xStart, int xEnd) {
            for (int x = xStart; x < xEnd; ++x) {
                float d = sdRoundRect(x + 0.5f, py, cx, cy, hx, hy, rad);
                float outCov = std::clamp(0.7f - d, 0.0f, 1.0f);
                if (outCov <= 0.001f) continue;
                if (borderW > 0.0f) {
                    float inCov = std::clamp(0.7f - (d + borderW), 0.0f, 1.0f);
                    if (doFill && inCov > 0.001f) blendPremul(row + x * 4, fR, fG, fB, clampByte(fA * inCov));
                    float bCov = std::clamp(outCov - inCov, 0.0f, 1.0f);
                    if (bCov > 0.001f) blendPremul(row + x * 4, bR, bG, bB, clampByte(bA * bCov));
                } else if (doFill) {
                    blendPremul(row + x * 4, fR, fG, fB, clampByte(fA * outCov));
                }
            }
        };

        if (!inYBand) {
            evalEdge(ix0, ix1);
        } else {
            evalEdge(ix0, inX0);
            if (doFill) {
                if (fA == 255) {
                    for (int x = inX0; x < inX1; ++x) setPremul(row + x * 4, fR, fG, fB, 255);
                } else if (fA > 0) {
                    for (int x = inX0; x < inX1; ++x) blendPremul(row + x * 4, fR, fG, fB, fA);
                }
            }
            evalEdge(inX1, ix1);
        }
    }
}

inline void fillRectBuf(uint8_t* buf, int bufW, int bufH, int x0, int y0, int x1, int y1,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    x0 = std::max(0, x0); y0 = std::max(0, y0);
    x1 = std::min(bufW, x1); y1 = std::min(bufH, y1);
    for (int y = y0; y < y1; ++y) {
        uint8_t* row = buf + static_cast<size_t>(y) * bufW * 4;
        for (int x = x0; x < x1; ++x) blendPremul(row + x * 4, r, g, b, a);
    }
}

inline void drawLineBuf(uint8_t* buf, int bufW, int bufH,
                        float ax, float ay, float bx, float by, float halfW,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255)
{
    int ix0 = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - halfW - 2.0f)));
    int iy0 = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - halfW - 2.0f)));
    int ix1 = std::min(bufW, static_cast<int>(std::ceil(std::max(ax, bx) + halfW + 2.0f)));
    int iy1 = std::min(bufH, static_cast<int>(std::ceil(std::max(ay, by) + halfW + 2.0f)));
    for (int y = iy0; y < iy1; ++y) {
        uint8_t* row = buf + static_cast<size_t>(y) * bufW * 4;
        for (int x = ix0; x < ix1; ++x) {
            float d = sdSegment(x + 0.5f, y + 0.5f, ax, ay, bx, by);
            float cov = std::clamp(halfW + 0.55f - d, 0.0f, 1.0f);
            if (cov > 0.001f) blendPremul(row + x * 4, r, g, b, clampByte(a * cov));
        }
    }
}

inline void drawUtgPointerCursor(uint8_t* bgra, int bufW, int bufH, int tipX, int tipY) {
    if (!bgra) return;
    static constexpr float pts[7][2] = {
        { 0.0f,  0.0f}, { 0.0f, 17.0f}, { 4.2f, 13.4f},
        { 7.6f, 19.6f}, {10.4f, 18.2f}, { 7.0f, 12.1f}, {12.2f, 11.8f}
    };
    int ix0 = std::max(0, tipX - 3), iy0 = std::max(0, tipY - 3);
    int ix1 = std::min(bufW - 1, tipX + 16), iy1 = std::min(bufH - 1, tipY + 23);
    for (int y = iy0; y <= iy1; ++y) {
        float py = static_cast<float>(y - tipY) + 0.5f;
        uint8_t* row = bgra + static_cast<size_t>(y) * bufW * 4;
        for (int x = ix0; x <= ix1; ++x) {
            float px = static_cast<float>(x - tipX) + 0.5f;
            bool inside = false;
            float minDist = 1e9f;
            for (int i = 0, j = 6; i < 7; j = i++) {
                float d = sdSegment(px, py, pts[j][0], pts[j][1], pts[i][0], pts[i][1]);
                if (d < minDist) minDist = d;
                bool cond = ((pts[i][1] > py) != (pts[j][1] > py)) &&
                            (px < (pts[j][0] - pts[i][0]) * (py - pts[i][1]) / (pts[j][1] - pts[i][1] + 1e-6f) + pts[i][0]);
                if (cond) inside = !inside;
            }
            if (inside) blendPremul(row + x * 4, 255, 255, 255, 255);
            float bCov = std::clamp(1.65f - minDist, 0.0f, 1.0f);
            if (bCov > 0.01f) blendPremul(row + x * 4, 16, 18, 22, clampByte(bCov * 255.0f));
        }
    }
}

} // namespace utg_speed

#endif // _WIN32
