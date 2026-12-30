#pragma once
// Zero-redraw GPU-side desktop capturer using DXGI Desktop Duplication (Windows 8/10/11).
// Reads directly from DWM's already-composited front buffer without calling GDI BitBlt/GetPixel
// or forcing Roblox/DWM to redraw. In a single AcquireNextFrame() per tick, copies ONLY:
//   - up to 2 single-pixel probes (role color, menu icon) into a 2x1 staging texture (8 bytes)
//   - up to 2 tight BGRA strips (speedometer strip + top-center "classic" banner strip)
//
// Link requirements:
//   MinGW / MSYS2: -ld3d11 -ldxgi -lgdi32 -luser32
//   MSVC:          d3d11.lib dxgi.lib gdi32.lib user32.lib

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace utg_speed {

struct ScreenPoint {
    int x = 0;
    int y = 0;
};

struct ScreenRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

class DxgiDesktopCapturer {
public:
    static constexpr int MAX_PROBES = 2;
    static constexpr int MAX_STRIPS = 2;

    ~DxgiDesktopCapturer() { releaseAll(); }

    bool ensureMonitor(int screenX, int screenY) {
        if (dupl_ && screenX >= outLeft_ && screenX < outLeft_ + outW_ &&
            screenY >= outTop_ && screenY < outTop_ + outH_) {
            return true;
        }
        return initForPoint(screenX, screenY);
    }

    // Grab up to 2 probe pixels AND up to 2 tight BGRA strips from ONE composited DWM frame.
    // - timeoutMs = 0: completely non-blocking during gameplay; if no new frame was presented since
    //   the previous tick, reuses cached probe colors & strip pixels with zero GPU work.
    bool captureProbesAndStrips(
        const ScreenPoint* probes, int probeCount, COLORREF* outProbeColors,
        const bool* wantStrip, const ScreenRect* strips, int stripCount,
        UINT timeoutMs = 0, bool* outFrameUpdated = nullptr)
    {
        if (probeCount < 0 || probeCount > MAX_PROBES) return false;
        if (probeCount > 0 && (!probes || !outProbeColors)) return false;
        if (stripCount < 0 || stripCount > MAX_STRIPS) return false;

        int anchorX = outLeft_ + outW_ / 2;
        int anchorY = outTop_  + outH_ / 2;
        if (probeCount > 0) {
            anchorX = probes[0].x;
            anchorY = probes[0].y;
        } else {
            for (int s = 0; s < stripCount; ++s) {
                if (wantStrip && wantStrip[s] && strips && strips[s].w > 0 && strips[s].h > 0) {
                    anchorX = strips[s].x + strips[s].w / 2;
                    anchorY = strips[s].y + strips[s].h / 2;
                    break;
                }
            }
        }
        if (!ensureMonitor(anchorX, anchorY)) return false;

        for (int s = 0; s < stripCount; ++s) {
            if (wantStrip && wantStrip[s]) {
                if (!strips || strips[s].w <= 0 || strips[s].h <= 0) return false;
                if (!ensureStripStaging(s, strips[s].w, strips[s].h)) return false;
            }
        }

        bool coordsChanged = (probeCount != lastProbeCount_);
        if (!coordsChanged) {
            for (int i = 0; i < probeCount; ++i) {
                if (probes[i].x != lastProbes_[i].x || probes[i].y != lastProbes_[i].y) {
                    coordsChanged = true;
                    break;
                }
            }
        }
        if (!coordsChanged) {
            for (int s = 0; s < MAX_STRIPS; ++s) {
                bool want = (s < stripCount && wantStrip && wantStrip[s]);
                if (want != strips_[s].lastHad) { coordsChanged = true; break; }
                if (want && (strips[s].x != strips_[s].lastRect.x || strips[s].y != strips_[s].lastRect.y ||
                             strips[s].w != strips_[s].lastRect.w || strips[s].h != strips_[s].lastRect.h)) {
                    coordsChanged = true;
                    break;
                }
            }
        }

        bool canUseCache = hasValidFrame_ && !coordsChanged;
        UINT effTimeout = canUseCache ? timeoutMs : std::max<UINT>(timeoutMs, 100);

        ID3D11Texture2D* desktopTex = nullptr;
        AcquireStatus status = acquireDesktopTexture(anchorX, anchorY, effTimeout, canUseCache, &desktopTex);

        if (status == AcquireStatus::UseCached) {
            for (int i = 0; i < probeCount; ++i) outProbeColors[i] = cachedProbeColors_[i];
            if (outFrameUpdated) *outFrameUpdated = false;
            return true;
        }
        if (status != AcquireStatus::GotTexture || !desktopTex) {
            return false;
        }

        D3D11_TEXTURE2D_DESC deskDesc{};
        desktopTex->GetDesc(&deskDesc);

        if (deskDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
            desktopTex->Release();
            dupl_->ReleaseFrame();
            hdrFormatDetected_ = true;
            return false;
        }

        // 1. Copy each probe pixel (1x1) into the 2x1 probe staging texture
        std::array<bool, MAX_PROBES> probeValid{};
        for (int i = 0; i < probeCount; ++i) {
            int lx = probes[i].x - outLeft_;
            int ly = probes[i].y - outTop_;
            if (lx >= 0 && ly >= 0 &&
                lx < static_cast<int>(deskDesc.Width) &&
                ly < static_cast<int>(deskDesc.Height)) {
                D3D11_BOX box{static_cast<UINT>(lx), static_cast<UINT>(ly), 0,
                              static_cast<UINT>(lx + 1), static_cast<UINT>(ly + 1), 1};
                context_->CopySubresourceRegion(probeStaging_, 0, static_cast<UINT>(i), 0, 0, desktopTex, 0, &box);
                probeValid[i] = true;
            }
        }

        // 2. Copy requested strips into their respective staging textures
        std::array<bool, MAX_STRIPS> copiedStrip{};
        for (int s = 0; s < stripCount; ++s) {
            if (!wantStrip || !wantStrip[s] || !strips_[s].staging) continue;
            const ScreenRect& r = strips[s];
            int localX = r.x - outLeft_;
            int localY = r.y - outTop_;
            int srcX0 = std::max(0, localX);
            int srcY0 = std::max(0, localY);
            int srcX1 = std::min(static_cast<int>(deskDesc.Width), localX + r.w);
            int srcY1 = std::min(static_cast<int>(deskDesc.Height), localY + r.h);
            if (srcX1 > srcX0 && srcY1 > srcY0) {
                D3D11_BOX box{static_cast<UINT>(srcX0), static_cast<UINT>(srcY0), 0,
                              static_cast<UINT>(srcX1), static_cast<UINT>(srcY1), 1};
                UINT dstX = static_cast<UINT>(srcX0 - localX);
                UINT dstY = static_cast<UINT>(srcY0 - localY);
                context_->CopySubresourceRegion(strips_[s].staging, 0, dstX, dstY, 0, desktopTex, 0, &box);
                copiedStrip[s] = true;
            }
        }

        desktopTex->Release();
        dupl_->ReleaseFrame();

        // 3. Map the 8-byte probe staging texture
        if (probeCount > 0) {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            HRESULT hr = context_->Map(probeStaging_, 0, D3D11_MAP_READ, 0, &mapped);
            if (FAILED(hr) || !mapped.pData) return false;
            const uint8_t* p = static_cast<const uint8_t*>(mapped.pData);
            for (int i = 0; i < probeCount; ++i) {
                cachedProbeColors_[i] = probeValid[i]
                    ? RGB(p[i * 4 + 2], p[i * 4 + 1], p[i * 4 + 0])
                    : RGB(0, 0, 0);
                outProbeColors[i] = cachedProbeColors_[i];
            }
            context_->Unmap(probeStaging_, 0);
        }

        // 4. Map each requested strip staging texture
        for (int s = 0; s < stripCount; ++s) {
            if (!wantStrip || !wantStrip[s]) continue;
            StripSlot& slot = strips_[s];
            if (!copiedStrip[s]) {
                std::fill(slot.pixels.begin(), slot.pixels.end(), 0);
            } else {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                HRESULT hr = context_->Map(slot.staging, 0, D3D11_MAP_READ, 0, &mapped);
                if (FAILED(hr) || !mapped.pData) return false;
                const size_t rowBytes = static_cast<size_t>(slot.w) * 4;
                const uint8_t* srcBase = static_cast<const uint8_t*>(mapped.pData);
                for (int y = 0; y < slot.h; ++y) {
                    std::memcpy(slot.pixels.data() + static_cast<size_t>(y) * rowBytes,
                                srcBase + static_cast<size_t>(y) * mapped.RowPitch,
                                rowBytes);
                }
                context_->Unmap(slot.staging, 0);
            }
        }

        hasValidFrame_ = true;
        lastProbeCount_ = probeCount;
        for (int i = 0; i < probeCount; ++i) lastProbes_[i] = probes[i];
        for (int s = 0; s < MAX_STRIPS; ++s) {
            bool want = (s < stripCount && wantStrip && wantStrip[s]);
            strips_[s].lastHad = want;
            if (want) strips_[s].lastRect = strips[s];
        }
        if (outFrameUpdated) *outFrameUpdated = true;
        return true;
    }

    // One-shot capture of an arbitrary screen rectangle (used ONLY during [F5]/role-overlap calibration).
    bool captureRectBGRA(const ScreenRect& rect, std::vector<uint8_t>& outBgra, UINT timeoutMs = 250) {
        if (rect.w <= 0 || rect.h <= 0) return false;
        int cx = rect.x + rect.w / 2;
        int cy = rect.y + rect.h / 2;
        if (!ensureMonitor(cx, cy)) return false;

        ID3D11Texture2D* desktopTex = nullptr;
        AcquireStatus status = acquireDesktopTexture(cx, cy, timeoutMs, false, &desktopTex);
        if (status != AcquireStatus::GotTexture || !desktopTex) return false;

        D3D11_TEXTURE2D_DESC deskDesc{};
        desktopTex->GetDesc(&deskDesc);
        if (deskDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
            desktopTex->Release();
            dupl_->ReleaseFrame();
            hdrFormatDetected_ = true;
            return false;
        }

        D3D11_TEXTURE2D_DESC td{};
        td.Width = static_cast<UINT>(rect.w);
        td.Height = static_cast<UINT>(rect.h);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

        ID3D11Texture2D* tempStaging = nullptr;
        HRESULT hr = device_->CreateTexture2D(&td, nullptr, &tempStaging);
        if (FAILED(hr) || !tempStaging) {
            desktopTex->Release();
            dupl_->ReleaseFrame();
            return false;
        }

        int localX = rect.x - outLeft_;
        int localY = rect.y - outTop_;
        int srcX0 = std::max(0, localX);
        int srcY0 = std::max(0, localY);
        int srcX1 = std::min(static_cast<int>(deskDesc.Width), localX + rect.w);
        int srcY1 = std::min(static_cast<int>(deskDesc.Height), localY + rect.h);

        bool copied = false;
        if (srcX1 > srcX0 && srcY1 > srcY0) {
            D3D11_BOX box{static_cast<UINT>(srcX0), static_cast<UINT>(srcY0), 0,
                          static_cast<UINT>(srcX1), static_cast<UINT>(srcY1), 1};
            UINT dstX = static_cast<UINT>(srcX0 - localX);
            UINT dstY = static_cast<UINT>(srcY0 - localY);
            context_->CopySubresourceRegion(tempStaging, 0, dstX, dstY, 0, desktopTex, 0, &box);
            copied = true;
        }

        desktopTex->Release();
        dupl_->ReleaseFrame();

        outBgra.assign(static_cast<size_t>(rect.w) * static_cast<size_t>(rect.h) * 4, 0);
        if (copied) {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            hr = context_->Map(tempStaging, 0, D3D11_MAP_READ, 0, &mapped);
            if (SUCCEEDED(hr) && mapped.pData) {
                const size_t rowBytes = static_cast<size_t>(rect.w) * 4;
                const uint8_t* srcBase = static_cast<const uint8_t*>(mapped.pData);
                for (int y = 0; y < rect.h; ++y) {
                    std::memcpy(outBgra.data() + static_cast<size_t>(y) * rowBytes,
                                srcBase + static_cast<size_t>(y) * mapped.RowPitch,
                                rowBytes);
                }
                context_->Unmap(tempStaging, 0);
            } else {
                copied = false;
            }
        }

        tempStaging->Release();
        hasValidFrame_ = false;
        return copied;
    }

    const uint8_t* stripData(int idx = 0) const {
        if (idx < 0 || idx >= MAX_STRIPS || strips_[idx].pixels.empty()) return nullptr;
        return strips_[idx].pixels.data();
    }
    int stripWidth(int idx = 0) const  { return (idx >= 0 && idx < MAX_STRIPS) ? strips_[idx].w : 0; }
    int stripHeight(int idx = 0) const { return (idx >= 0 && idx < MAX_STRIPS) ? strips_[idx].h : 0; }
    int stripStride(int idx = 0) const { return stripWidth(idx) * 4; }
    bool isHdrUnsupported() const { return hdrFormatDetected_; }

private:
    enum class AcquireStatus { Failed, UseCached, GotTexture };

    struct StripSlot {
        ID3D11Texture2D* staging = nullptr;
        int w = 0, h = 0;
        bool lastHad = false;
        ScreenRect lastRect{};
        std::vector<uint8_t> pixels;
    };

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGIOutputDuplication* dupl_ = nullptr;
    ID3D11Texture2D* probeStaging_ = nullptr;
    std::array<StripSlot, MAX_STRIPS> strips_{};

    int outLeft_ = 0, outTop_ = 0, outW_ = 0, outH_ = 0;
    bool hasValidFrame_ = false;
    bool hdrFormatDetected_ = false;

    int lastProbeCount_ = 0;
    std::array<ScreenPoint, MAX_PROBES> lastProbes_{};
    std::array<COLORREF, MAX_PROBES> cachedProbeColors_{};

    template <typename T>
    static void safeRelease(T*& p) {
        if (p) { p->Release(); p = nullptr; }
    }

    bool initForPoint(int targetScreenX, int targetScreenY) {
        releaseAll();

        IDXGIFactory1* factory = nullptr;
        HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory));
        if (FAILED(hr) || !factory) return false;

        IDXGIAdapter1* chosenAdapter = nullptr;
        IDXGIOutput* chosenOutput = nullptr;
        DXGI_OUTPUT_DESC chosenDesc{};

        IDXGIAdapter1* fallbackAdapter = nullptr;
        IDXGIOutput* fallbackOutput = nullptr;
        DXGI_OUTPUT_DESC fallbackDesc{};

        for (UINT ai = 0; ; ++ai) {
            IDXGIAdapter1* adapter = nullptr;
            if (factory->EnumAdapters1(ai, &adapter) == DXGI_ERROR_NOT_FOUND) break;
            if (!adapter) continue;

            for (UINT oi = 0; ; ++oi) {
                IDXGIOutput* output = nullptr;
                if (adapter->EnumOutputs(oi, &output) == DXGI_ERROR_NOT_FOUND) break;
                if (!output) continue;

                DXGI_OUTPUT_DESC desc{};
                if (SUCCEEDED(output->GetDesc(&desc)) && desc.AttachedToDesktop) {
                    const RECT& rc = desc.DesktopCoordinates;
                    bool contains = (targetScreenX >= rc.left && targetScreenX < rc.right &&
                                     targetScreenY >= rc.top && targetScreenY < rc.bottom);
                    if (contains && !chosenOutput) {
                        chosenAdapter = adapter; chosenAdapter->AddRef();
                        chosenOutput = output;   chosenOutput->AddRef();
                        chosenDesc = desc;
                    } else if (!fallbackOutput) {
                        fallbackAdapter = adapter; fallbackAdapter->AddRef();
                        fallbackOutput = output;   fallbackOutput->AddRef();
                        fallbackDesc = desc;
                    }
                }
                output->Release();
                if (chosenOutput) break;
            }
            adapter->Release();
            if (chosenOutput) break;
        }
        factory->Release();

        if (!chosenOutput) {
            chosenAdapter = fallbackAdapter;
            chosenOutput = fallbackOutput;
            chosenDesc = fallbackDesc;
            fallbackAdapter = nullptr;
            fallbackOutput = nullptr;
        } else {
            safeRelease(fallbackAdapter);
            safeRelease(fallbackOutput);
        }

        if (!chosenAdapter || !chosenOutput) {
            safeRelease(chosenAdapter);
            safeRelease(chosenOutput);
            return false;
        }

        outLeft_ = chosenDesc.DesktopCoordinates.left;
        outTop_  = chosenDesc.DesktopCoordinates.top;
        outW_    = chosenDesc.DesktopCoordinates.right - chosenDesc.DesktopCoordinates.left;
        outH_    = chosenDesc.DesktopCoordinates.bottom - chosenDesc.DesktopCoordinates.top;

        D3D_FEATURE_LEVEL flOut{};
        const D3D_FEATURE_LEVEL fls[] = {
            D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
        };
        hr = D3D11CreateDevice(
            chosenAdapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
            fls, static_cast<UINT>(sizeof(fls) / sizeof(fls[0])),
            D3D11_SDK_VERSION, &device_, &flOut, &context_);

        IDXGIOutput1* output1 = nullptr;
        if (SUCCEEDED(hr) && device_ && context_) {
            hr = chosenOutput->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void**>(&output1));
        }
        if (SUCCEEDED(hr) && output1) {
            hr = output1->DuplicateOutput(device_, &dupl_);
        }

        safeRelease(output1);
        safeRelease(chosenOutput);
        safeRelease(chosenAdapter);

        if (FAILED(hr) || !dupl_) { releaseAll(); return false; }

        D3D11_TEXTURE2D_DESC pd{};
        pd.Width = MAX_PROBES;
        pd.Height = 1;
        pd.MipLevels = 1;
        pd.ArraySize = 1;
        pd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        pd.SampleDesc.Count = 1;
        pd.Usage = D3D11_USAGE_STAGING;
        pd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device_->CreateTexture2D(&pd, nullptr, &probeStaging_)) || !probeStaging_) {
            releaseAll();
            return false;
        }
        return true;
    }

    bool ensureStripStaging(int idx, int w, int h) {
        if (!device_ || idx < 0 || idx >= MAX_STRIPS || w <= 0 || h <= 0) return false;
        StripSlot& slot = strips_[idx];
        if (slot.staging && slot.w == w && slot.h == h) return true;

        safeRelease(slot.staging);
        slot.w = w;
        slot.h = h;
        hasValidFrame_ = false;
        slot.pixels.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0);

        D3D11_TEXTURE2D_DESC td{};
        td.Width = static_cast<UINT>(w);
        td.Height = static_cast<UINT>(h);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

        if (FAILED(device_->CreateTexture2D(&td, nullptr, &slot.staging)) || !slot.staging) {
            slot.w = slot.h = 0;
            slot.pixels.clear();
            return false;
        }
        return true;
    }

    AcquireStatus acquireDesktopTexture(
        int anchorX, int anchorY, UINT timeoutMs, bool canUseCache,
        ID3D11Texture2D** outTex)
    {
        *outTex = nullptr;
        DXGI_OUTDUPL_FRAME_INFO info{};
        UINT curTimeout = timeoutMs;

        for (int attempt = 0; attempt < 4; ++attempt) {
            IDXGIResource* res = nullptr;
            HRESULT hr = dupl_->AcquireNextFrame(curTimeout, &info, &res);

            if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
                return canUseCache ? AcquireStatus::UseCached : AcquireStatus::Failed;
            }

            if (hr == DXGI_ERROR_ACCESS_LOST) {
                std::array<std::pair<int, int>, MAX_STRIPS> savedDims{};
                for (int s = 0; s < MAX_STRIPS; ++s) savedDims[s] = {strips_[s].w, strips_[s].h};
                if (!initForPoint(anchorX, anchorY)) return AcquireStatus::Failed;
                for (int s = 0; s < MAX_STRIPS; ++s) {
                    if (savedDims[s].first > 0 && savedDims[s].second > 0) {
                        ensureStripStaging(s, savedDims[s].first, savedDims[s].second);
                    }
                }
                curTimeout = std::max<UINT>(timeoutMs, 100);
                canUseCache = false;
                continue;
            }

            if (FAILED(hr) || !res) return AcquireStatus::Failed;

            if (info.LastPresentTime.QuadPart == 0) {
                res->Release();
                dupl_->ReleaseFrame();
                if (canUseCache) return AcquireStatus::UseCached;
                curTimeout = std::max<UINT>(timeoutMs, 100);
                continue;
            }

            hr = res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(outTex));
            res->Release();
            if (FAILED(hr) || !(*outTex)) {
                dupl_->ReleaseFrame();
                return AcquireStatus::Failed;
            }
            return AcquireStatus::GotTexture;
        }
        return canUseCache ? AcquireStatus::UseCached : AcquireStatus::Failed;
    }

    void releaseAll() {
        for (auto& slot : strips_) {
            safeRelease(slot.staging);
            slot.w = slot.h = 0;
            slot.lastHad = false;
            slot.pixels.clear();
        }
        safeRelease(probeStaging_);
        safeRelease(dupl_);
        safeRelease(context_);
        safeRelease(device_);
        hasValidFrame_ = false;
        lastProbeCount_ = 0;
    }
};

} // namespace utg_speed

#endif // _WIN32
