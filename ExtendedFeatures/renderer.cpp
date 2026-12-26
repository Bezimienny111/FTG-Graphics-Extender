#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "renderer.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <new>
#include <memory>
#include <cstring>
#include "vulkan_display.h"
#include "ftgVertex.h"
#include "ftgPixel.h"

#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "gdi32.lib")

namespace Video {
using Microsoft::WRL::ComPtr;

class Display {
    std::unique_ptr<VulkanDisplay> vulkan;
    HWND window{};
    bool borderless{};
    bool gdi{};
    UINT width{}, height{};
    // Load only for DX11. Keep the module alive until every GPU object is released.
    std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)> runtime{nullptr, FreeLibrary};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11Texture2D> pixels;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11Texture2D> terrain;
    ComPtr<ID3D11ShaderResourceView> terrainView;
    ComPtr<ID3D11Texture2D> original;
    ComPtr<ID3D11ShaderResourceView> originalView;
    DWORD lastOriginal = 0;
    ComPtr<ID3D11Buffer> constants;
    DWORD lastMap = 0, lastZones = 0;
    bool windLoaded = false;
    bool filtering = false;

    void UpdateFilter(const Filter& filter) {
        if (!constants) return;
        MapParams params{};
        if (terrainView && filter.Fits(width, height)) {
            params = filter.params;
            params.offset = height + 128;
            if (filter.wind && !windLoaded) {
                const D3D11_BOX tile{0, UINT(params.offset), 0, 512, UINT(params.offset) + 512, 1};
                context->UpdateSubresource(terrain.Get(), 0, &tile, filter.wind, 1024, 0);
                windLoaded = true;
            }
            if (!filtering || lastMap != filter.generation) {
                const D3D11_BOX area{0, 0, 0, UINT(params.width), UINT(params.height), 1};
                if (filter.original && (!filtering || lastOriginal != filter.originalGeneration)) {
                    context->UpdateSubresource(original.Get(), 0, &area, filter.original, params.width * 2, 0);
                    lastOriginal = filter.originalGeneration;
                    if (performanceLog) ++timing.originalUploads;
                }
                context->UpdateSubresource(terrain.Get(), 0, &area, filter.reference, params.width * 2, 0);
                if (filter.zones && (!filtering || lastZones != filter.zoneGeneration)) {
                    const UINT stride = filter.Stride();
                    const D3D11_BOX mask{area.right, 0, 0, area.right + stride, area.bottom, 1};
                    context->UpdateSubresource(terrain.Get(), 0, &mask, filter.zones, stride * 2, 0);
                    if (performanceLog) ++timing.zoneUploads;
                    lastZones = filter.zoneGeneration;
                }
                lastMap = filter.generation;
            }
        }
        if (filtering || params.flags) context->UpdateSubresource(constants.Get(), 0, nullptr, &params, 0, 0);
        filtering = params.flags != 0;
    }

public:
    HRESULT Start(HWND hwnd, bool noFrame, Renderer mode, Log logger) {
        canComposite = false;
        weatherWidth = weatherHeight = 0;
        window = hwnd;
        borderless = noFrame;
        RECT client{};
        if (!GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0) return E_INVALIDARG;
        width = client.right;
        height = client.bottom;
        gdi = mode == Renderer::DirectDraw;
        if (gdi) return S_OK;
        if (mode == Renderer::Vulkan) {
            vulkan.reset(new (std::nothrow) VulkanDisplay);
            return vulkan ? vulkan->Start(window, width, height, logger) : E_OUTOFMEMORY;
        }
        DXGI_SWAP_CHAIN_DESC chain{};
        chain.BufferDesc.Width = width;
        chain.BufferDesc.Height = height;
        chain.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        chain.SampleDesc.Count = 1;
        chain.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        chain.BufferCount = 1;
        chain.OutputWindow = window;
        chain.Windowed = TRUE;
        chain.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        runtime.reset(LoadLibraryExW(L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
        if (!runtime) return HRESULT_FROM_WIN32(GetLastError());
        auto create = reinterpret_cast<decltype(&D3D11CreateDeviceAndSwapChain)>(
            GetProcAddress(runtime.get(), "D3D11CreateDeviceAndSwapChain"));
        if (!create) return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        HRESULT hr = create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            nullptr, 0, D3D11_SDK_VERSION, &chain, &swap, &device, nullptr, &context);
        if (FAILED(hr)) return hr;
        ComPtr<IDXGIFactory> factory;
        if (SUCCEEDED(swap->GetParent(IID_PPV_ARGS(&factory))))
            factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
        ComPtr<ID3D11Texture2D> back;
        hr = swap->GetBuffer(0, IID_PPV_ARGS(&back));
        if (FAILED(hr)) return hr;
        hr = device->CreateRenderTargetView(back.Get(), nullptr, &target);
        if (FAILED(hr)) return hr;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R16_UINT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        hr = device->CreateTexture2D(&desc, nullptr, &pixels);
        if (FAILED(hr)) return hr;
        hr = device->CreateShaderResourceView(pixels.Get(), nullptr, &view);
        if (FAILED(hr)) return hr;
        desc.Width += 128;
        desc.Width = std::max(512u, desc.Width + ZoneStride(desc.Width));
        desc.Height += 128 + 512;
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = sizeof(MapParams);
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        const MapParams zero{};
        D3D11_SUBRESOURCE_DATA init{&zero, 0, 0};
        if (SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &terrain)) &&
            SUCCEEDED(device->CreateShaderResourceView(terrain.Get(), nullptr, &terrainView)) &&
            SUCCEEDED(device->CreateBuffer(&cb, &init, &constants))) {
            weatherWidth = width + 128;
            weatherHeight = height + 128;
            context->PSSetShaderResources(1, 1, terrainView.GetAddressOf());
            context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            desc.Width = width + 128;
            desc.Height = height + 128;
            if (gpuComposite && SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &original)) &&
                SUCCEEDED(device->CreateShaderResourceView(original.Get(), nullptr, &originalView))) {
                context->PSSetShaderResources(2, 1, originalView.GetAddressOf());
                canComposite = true;
            }
            if (logger) logger("DX11 map composition: %s", canComposite ? "GPU" : "CPU");
        } else if (logger) logger("DX11 map filters unavailable");
        hr = device->CreateVertexShader(ftgVertex, sizeof(ftgVertex), nullptr, &vertex);
        if (FAILED(hr)) return hr;
        hr = device->CreatePixelShader(ftgPixel, sizeof(ftgPixel), nullptr, &pixel);
        if (FAILED(hr)) return hr;
        const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        context->RSSetViewports(1, &viewport);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertex.Get(), nullptr, 0);
        context->PSSetShader(pixel.Get(), nullptr, 0);
        context->PSSetShaderResources(0, 1, view.GetAddressOf());
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        return S_OK;
    }

    // FTG writes screen coordinates into its primary surface, including its legacy frame offsets.
    HRESULT Draw(const DDSURFACEDESC& src) {
        const auto filter = mapFilter;
        mapFilter = {};
        RECT bounds{};
        if (!GetWindowRect(window, &bounds) || IsIconic(window)) return S_FALSE;
        LONG x = bounds.left, y = bounds.top;
        if (!borderless) {
            x += 4;
            y += GetSystemMetrics(SM_CYCAPTION) + GetSystemMetrics(SM_CYFIXEDFRAME);
        }
        if (!src.lpSurface || src.lPitch <= 0 || static_cast<UINT>(src.lPitch) < src.dwWidth * 2 ||
            src.dwWidth < width || src.dwHeight < height) return E_INVALIDARG;
        // The game wraps negative or oversized screen coordinates into the primary surface.
        const UINT sx = static_cast<UINT>((x % LONG(src.dwWidth) + LONG(src.dwWidth)) % LONG(src.dwWidth));
        const UINT sy = static_cast<UINT>((y % LONG(src.dwHeight) + LONG(src.dwHeight)) % LONG(src.dwHeight));
        const UINT firstWidth = std::min<UINT>(width, src.dwWidth - sx);
        const UINT firstHeight = std::min<UINT>(height, src.dwHeight - sy);
        const auto uploadStart = vulkan && performanceLog ? MapTiming::Now() : 0;
        const auto priorWait = timing.fence.total;
        if (vulkan) {
            const HRESULT status = vulkan->BeginFrame(filter);
            if (status != S_OK) return status;
        }
        // Present the same RGB565 surface on a true-color desktop. The DIB
        // width includes DirectDraw row padding. A negative height is top-down.
        struct {
            BITMAPINFOHEADER header;
            DWORD masks[3];
        } dib{{}, {0xf800, 0x07e0, 0x001f}};
        HDC dc = nullptr;
        bool copied = true;
        if (gdi) {
            if (src.lPitch % 4) return DDERR_INVALIDPARAMS;
            dib.header.biSize = sizeof(BITMAPINFOHEADER);
            dib.header.biWidth = src.lPitch / 2;
            dib.header.biHeight = -static_cast<LONG>(src.dwHeight);
            dib.header.biPlanes = 1;
            dib.header.biBitCount = 16;
            dib.header.biCompression = BI_BITFIELDS;
            dc = GetDC(window);
            if (!dc) return E_FAIL;
        }
        auto copy = [&](UINT dx, UINT dy, UINT w, UINT h, UINT col, UINT row) {
            if (dc && w && h) {
                const int lines = StretchDIBits(dc, dx, dy, w, h, col, row, w, h, src.lpSurface,
                    reinterpret_cast<const BITMAPINFO*>(&dib), DIB_RGB_COLORS, SRCCOPY);
                if (lines <= 0) copied = false;
                return;
            }
            if (!w || !h) return;
            D3D11_BOX box{dx, dy, 0, dx + w, dy + h, 1};
            const auto* start = static_cast<const BYTE*>(src.lpSurface) + row * src.lPitch + col * 2;
            if (vulkan) return vulkan->Copy(dx, dy, w, h, start, src.lPitch);
            context->UpdateSubresource(pixels.Get(), 0, &box, start, src.lPitch, 0);
        };
        copy(0, 0, firstWidth, firstHeight, sx, sy);
        copy(firstWidth, 0, width - firstWidth, firstHeight, 0, sy);
        copy(0, firstHeight, firstWidth, height - firstHeight, sx, 0);
        copy(firstWidth, firstHeight, width - firstWidth, height - firstHeight, 0, 0);
        if (vulkan) vulkan->FlushUploads();
        if (vulkan && performanceLog)
            timing.upload.Add(MapTiming::Now() - uploadStart - (timing.fence.total - priorWait));
        if (dc) {
            ReleaseDC(window, dc);
            return copied ? S_OK : E_FAIL;
        }
        if (!vulkan) {
            UpdateFilter(filter);
            context->Draw(3, 0);
        }
        return S_OK;
    }

    HRESULT Present() {
        if (gdi) return S_OK;
        return vulkan ? vulkan->Present() : swap->Present(0, 0);
    }
#ifdef FTG_WINDOW_PROXY_TEST
    bool CheckColors() {
        ComPtr<ID3D11Texture2D> back, staging;
        if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
        D3D11_TEXTURE2D_DESC desc{};
        back->GetDesc(&desc);
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return false;
        context->CopyResource(staging.Get(), back.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        const auto* row = static_cast<const DWORD*>(mapped.pData);
        const bool ok = row[0] == 0xffff0000 && row[1] == 0xff00ff00 && row[2] == 0xff0000ff;
        context->Unmap(staging.Get(), 0);
        return ok;
    }
#endif
};

// Both supported builds query IDirectDraw2 and reuse a single windowed primary.
// Keep native DirectDraw for mode enumeration, offscreen surfaces and software blits.
class WindowDraw final : public IDirectDraw, public IDirectDraw2, public IDirectDrawSurface {
    LONG refs = 1;
    ComPtr<IDirectDraw2> native;
    ComPtr<IDirectDrawSurface> surface;
    Display display;
    Renderer mode;
    Log log;
    bool firstFrame = true;
    bool reportedError = false;
    bool writeLock = false;

    HRESULT Show(HRESULT status) {
        if (FAILED(status)) return status;
        const auto began = performanceLog ? MapTiming::Now() : 0;
        DDSURFACEDESC frame{};
        frame.dwSize = sizeof(frame);
        const DWORD lockFlags = DDLOCK_WAIT | DDLOCK_READONLY |
            (mode == Renderer::DirectDraw ? DDLOCK_NOSYSLOCK : 0);
        HRESULT hr = surface->Lock(nullptr, &frame, lockFlags, nullptr);
        if (SUCCEEDED(hr)) {
            hr = display.Draw(frame);
            surface->Unlock(nullptr);
            if (hr == S_OK) hr = display.Present();
        }
        if (performanceLog) timing.Presented(began, MapTiming::Now());
        if (hr == S_OK) frameRate.Tick();
        if (hr == S_OK && firstFrame) {
            firstFrame = false;
            log("%s: first RGB565 frame presented, surface %lux%lu, pitch %ld", Name(mode),
                frame.dwWidth, frame.dwHeight, frame.lPitch);
        } else if (FAILED(hr) && !reportedError) {
            reportedError = true;
            log("%s: presentation failed (0x%08lX)", Name(mode), hr);
        }
        return status;
    }

public:
    WindowDraw(Renderer renderer, Log logger) : mode(renderer), log(logger) {}
    HRESULT Start(HWND window, bool noFrame, IDirectDraw* original) {
        HRESULT hr = original->QueryInterface(IID_IDirectDraw2, reinterpret_cast<void**>(native.GetAddressOf()));
        if (FAILED(hr)) return hr;
        if (mode == Renderer::DirectDraw) {
            DDSURFACEDESC desktop{};
            desktop.dwSize = sizeof(desktop);
            if (SUCCEEDED(native->GetDisplayMode(&desktop)) && desktop.ddpfPixelFormat.dwRGBBitCount == 16)
                return S_FALSE;
        }
        hr = native->SetCooperativeLevel(window, DDSCL_NORMAL);
        if (FAILED(hr)) return hr;
        RECT client{};
        if (!GetClientRect(window, &client)) return E_INVALIDARG;
        DDSURFACEDESC desc{};
        desc.dwSize = sizeof(desc);
        desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
        desc.dwWidth = std::max<LONG>(GetSystemMetrics(SM_CXSCREEN), client.right);
        desc.dwHeight = std::max<LONG>(GetSystemMetrics(SM_CYSCREEN), client.bottom);
        desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
        auto& pf = desc.ddpfPixelFormat;
        pf.dwSize = sizeof(pf);
        pf.dwFlags = DDPF_RGB;
        pf.dwRGBBitCount = 16;
        pf.dwRBitMask = 0xf800;
        pf.dwGBitMask = 0x07e0;
        pf.dwBBitMask = 0x001f;
        hr = native->CreateSurface(&desc, &surface, nullptr);
        if (FAILED(hr)) return hr;
        DDPIXELFORMAT actual{};
        actual.dwSize = sizeof(actual);
        hr = surface->GetPixelFormat(&actual);
        if (FAILED(hr) || actual.dwRGBBitCount != 16 || actual.dwRBitMask != pf.dwRBitMask ||
            actual.dwGBitMask != pf.dwGBitMask || actual.dwBBitMask != pf.dwBBitMask) return DDERR_INVALIDPIXELFORMAT;
        return display.Start(window, noFrame, mode, log);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id == IID_IUnknown || id == IID_IDirectDraw) *out = static_cast<IDirectDraw*>(this);
        else if (id == IID_IDirectDraw2) *out = static_cast<IDirectDraw2*>(this);
        else if (id == IID_IDirectDrawSurface) *out = static_cast<IDirectDrawSurface*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = InterlockedDecrement(&refs);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE CreateSurface(DDSURFACEDESC* desc, IDirectDrawSurface** out, IUnknown* outer) override {
        if (!desc || !out || outer) return native->CreateSurface(desc, out, outer);
        if (!(desc->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE)) {
            // FTG assumes implicit-format bitmaps have the same two-byte pixels as the primary.
            if (!(desc->ddsCaps.dwCaps & DDSCAPS_OFFSCREENPLAIN) || (desc->dwFlags & DDSD_PIXELFORMAT))
                return native->CreateSurface(desc, out, outer);
            DDSURFACEDESC bitmap = *desc;
            bitmap.dwFlags |= DDSD_PIXELFORMAT;
            bitmap.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
            HRESULT hr = surface->GetPixelFormat(&bitmap.ddpfPixelFormat);
            if (FAILED(hr)) return hr;
            bitmap.ddsCaps.dwCaps &= ~(DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM | DDSCAPS_NONLOCALVIDMEM);
            bitmap.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY;
            return native->CreateSurface(&bitmap, out, outer);
        }
        *out = static_cast<IDirectDrawSurface*>(this);
        AddRef();
        return DD_OK;
    }
    HRESULT STDMETHODCALLTYPE Lock(RECT* rect, DDSURFACEDESC* desc, DWORD flags, HANDLE event) override {
        HRESULT hr = surface->Lock(rect, desc, flags, event);
        if (SUCCEEDED(hr)) writeLock = !(flags & DDLOCK_READONLY);
        return hr;
    }
    HRESULT STDMETHODCALLTYPE Unlock(void* ptr) override {
        HRESULT hr = surface->Unlock(ptr);
        return writeLock ? Show(hr) : hr;
    }
    HRESULT STDMETHODCALLTYPE Blt(RECT* dst, IDirectDrawSurface* src, RECT* area, DWORD flags, DDBLTFX* fx) override {
        return Show(surface->Blt(dst, src == this ? surface.Get() : src, area, flags, fx));
    }
    HRESULT STDMETHODCALLTYPE BltFast(DWORD x, DWORD y, IDirectDrawSurface* src, RECT* area, DWORD flags) override {
        return Show(surface->BltFast(x, y, src == this ? surface.Get() : src, area, flags));
    }
    HRESULT STDMETHODCALLTYPE ReleaseDC(HDC dc) override { return Show(surface->ReleaseDC(dc)); }

    HRESULT STDMETHODCALLTYPE Compact() override { return native->Compact(); }
    HRESULT STDMETHODCALLTYPE CreateClipper(DWORD a, LPDIRECTDRAWCLIPPER* b, IUnknown* c) override {
        return native->CreateClipper(a, b, c);
    }
    HRESULT STDMETHODCALLTYPE CreatePalette(DWORD a, LPPALETTEENTRY b, LPDIRECTDRAWPALETTE* c, IUnknown* d) override {
        return native->CreatePalette(a, b, c, d);
    }
    HRESULT STDMETHODCALLTYPE DuplicateSurface(LPDIRECTDRAWSURFACE a, LPDIRECTDRAWSURFACE* b) override {
        return native->DuplicateSurface(a, b);
    }
    HRESULT STDMETHODCALLTYPE EnumDisplayModes(DWORD a, LPDDSURFACEDESC b, LPVOID c, LPDDENUMMODESCALLBACK d) override {
        return native->EnumDisplayModes(a, b, c, d);
    }
    HRESULT STDMETHODCALLTYPE EnumSurfaces(DWORD a, LPDDSURFACEDESC b, LPVOID c, LPDDENUMSURFACESCALLBACK d) override {
        return native->EnumSurfaces(a, b, c, d);
    }
    HRESULT STDMETHODCALLTYPE FlipToGDISurface() override { return native->FlipToGDISurface(); }
    HRESULT STDMETHODCALLTYPE GetCaps(LPDDCAPS a, LPDDCAPS b) override { return native->GetCaps(a, b); }
    HRESULT STDMETHODCALLTYPE GetDisplayMode(LPDDSURFACEDESC desc) override {
        const HRESULT hr = native->GetDisplayMode(desc);
        if (SUCCEEDED(hr) && desc && mode == Renderer::DirectDraw) {
            desc->lPitch = (desc->dwWidth * 2 + 3) & ~3u;
            desc->ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
            return surface->GetPixelFormat(&desc->ddpfPixelFormat);
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE GetFourCCCodes(LPDWORD a, LPDWORD b) override { return native->GetFourCCCodes(a, b); }
    HRESULT STDMETHODCALLTYPE GetGDISurface(LPDIRECTDRAWSURFACE* a) override { return native->GetGDISurface(a); }
    HRESULT STDMETHODCALLTYPE GetMonitorFrequency(LPDWORD a) override { return native->GetMonitorFrequency(a); }
    HRESULT STDMETHODCALLTYPE GetScanLine(LPDWORD a) override { return native->GetScanLine(a); }
    HRESULT STDMETHODCALLTYPE GetVerticalBlankStatus(LPBOOL a) override { return native->GetVerticalBlankStatus(a); }
    HRESULT STDMETHODCALLTYPE Initialize(GUID* a) override { return native->Initialize(a); }
    HRESULT STDMETHODCALLTYPE RestoreDisplayMode() override { return native->RestoreDisplayMode(); }
    HRESULT STDMETHODCALLTYPE SetCooperativeLevel(HWND a, DWORD b) override { return native->SetCooperativeLevel(a, b); }
    HRESULT STDMETHODCALLTYPE SetDisplayMode(DWORD a, DWORD b, DWORD c) override {
        return native->SetDisplayMode(a, b, c, 0, 0);
    }
    HRESULT STDMETHODCALLTYPE SetDisplayMode(DWORD a, DWORD b, DWORD c, DWORD d, DWORD e) override {
        return native->SetDisplayMode(a, b, c, d, e);
    }
    HRESULT STDMETHODCALLTYPE WaitForVerticalBlank(DWORD a, HANDLE b) override {
        return native->WaitForVerticalBlank(a, b);
    }
    HRESULT STDMETHODCALLTYPE GetAvailableVidMem(LPDDSCAPS a, LPDWORD b, LPDWORD c) override {
        return native->GetAvailableVidMem(a, b, c);
    }

    HRESULT STDMETHODCALLTYPE AddAttachedSurface(LPDIRECTDRAWSURFACE a) override {
        return surface->AddAttachedSurface(a);
    }
    HRESULT STDMETHODCALLTYPE AddOverlayDirtyRect(LPRECT a) override { return surface->AddOverlayDirtyRect(a); }
    HRESULT STDMETHODCALLTYPE BltBatch(LPDDBLTBATCH a, DWORD b, DWORD c) override { return surface->BltBatch(a, b, c); }
    HRESULT STDMETHODCALLTYPE DeleteAttachedSurface(DWORD a, LPDIRECTDRAWSURFACE b) override {
        return surface->DeleteAttachedSurface(a, b);
    }
    HRESULT STDMETHODCALLTYPE EnumAttachedSurfaces(LPVOID a, LPDDENUMSURFACESCALLBACK b) override {
        return surface->EnumAttachedSurfaces(a, b);
    }
    HRESULT STDMETHODCALLTYPE EnumOverlayZOrders(DWORD a, LPVOID b, LPDDENUMSURFACESCALLBACK c) override {
        return surface->EnumOverlayZOrders(a, b, c);
    }
    HRESULT STDMETHODCALLTYPE Flip(LPDIRECTDRAWSURFACE a, DWORD b) override { return surface->Flip(a, b); }
    HRESULT STDMETHODCALLTYPE GetAttachedSurface(LPDDSCAPS a, LPDIRECTDRAWSURFACE* b) override {
        return surface->GetAttachedSurface(a, b);
    }
    HRESULT STDMETHODCALLTYPE GetBltStatus(DWORD a) override { return surface->GetBltStatus(a); }
    HRESULT STDMETHODCALLTYPE GetCaps(LPDDSCAPS a) override { return surface->GetCaps(a); }
    HRESULT STDMETHODCALLTYPE GetClipper(LPDIRECTDRAWCLIPPER* a) override { return surface->GetClipper(a); }
    HRESULT STDMETHODCALLTYPE GetColorKey(DWORD a, LPDDCOLORKEY b) override { return surface->GetColorKey(a, b); }
    HRESULT STDMETHODCALLTYPE GetDC(HDC* a) override { return surface->GetDC(a); }
    HRESULT STDMETHODCALLTYPE GetFlipStatus(DWORD a) override { return surface->GetFlipStatus(a); }
    HRESULT STDMETHODCALLTYPE GetOverlayPosition(LPLONG a, LPLONG b) override {
        return surface->GetOverlayPosition(a, b);
    }
    HRESULT STDMETHODCALLTYPE GetPalette(LPDIRECTDRAWPALETTE* a) override { return surface->GetPalette(a); }
    HRESULT STDMETHODCALLTYPE GetPixelFormat(LPDDPIXELFORMAT a) override { return surface->GetPixelFormat(a); }
    HRESULT STDMETHODCALLTYPE GetSurfaceDesc(LPDDSURFACEDESC a) override { return surface->GetSurfaceDesc(a); }
    HRESULT STDMETHODCALLTYPE Initialize(LPDIRECTDRAW a, LPDDSURFACEDESC b) override {
        return surface->Initialize(a, b);
    }
    HRESULT STDMETHODCALLTYPE IsLost() override { return surface->IsLost(); }
    HRESULT STDMETHODCALLTYPE Restore() override { return surface->Restore(); }
    HRESULT STDMETHODCALLTYPE SetClipper(LPDIRECTDRAWCLIPPER a) override { return surface->SetClipper(a); }
    HRESULT STDMETHODCALLTYPE SetColorKey(DWORD a, LPDDCOLORKEY b) override { return surface->SetColorKey(a, b); }
    HRESULT STDMETHODCALLTYPE SetOverlayPosition(LONG a, LONG b) override { return surface->SetOverlayPosition(a, b); }
    HRESULT STDMETHODCALLTYPE SetPalette(LPDIRECTDRAWPALETTE a) override { return surface->SetPalette(a); }
    HRESULT STDMETHODCALLTYPE UpdateOverlay(LPRECT a, LPDIRECTDRAWSURFACE b, LPRECT c, DWORD d, LPDDOVERLAYFX e) override {
        return surface->UpdateOverlay(a, b, c, d, e);
    }
    HRESULT STDMETHODCALLTYPE UpdateOverlayDisplay(DWORD a) override { return surface->UpdateOverlayDisplay(a); }
    HRESULT STDMETHODCALLTYPE UpdateOverlayZOrder(DWORD a, LPDIRECTDRAWSURFACE b) override {
        return surface->UpdateOverlayZOrder(a, b);
    }
};

HRESULT Enable(Renderer mode, HWND window, bool borderless, IDirectDraw** draw, Log log) {
    auto* proxy = new (std::nothrow) WindowDraw(mode, log);
    if (!proxy) return E_OUTOFMEMORY;
    HRESULT hr = proxy->Start(window, borderless, *draw);
    if (hr == S_OK) {
        presenting = true;
        (*draw)->Release();
        *draw = static_cast<IDirectDraw*>(proxy);
    } else {
        proxy->Release();
    }
    return hr;
}

#ifdef FTG_WINDOW_PROXY_TEST
bool TestRenderer(IDirectDraw* original, Log logger) {
    static_assert(Next(Renderer::DirectDraw) == Renderer::DX11 && Next(Renderer::DX11) == Renderer::Vulkan &&
                  Next(Renderer::Vulkan) == Renderer::DirectDraw);
    if (Parse(L"vULkAn") != Renderer::Vulkan || Parse(L"unknown") != Renderer::DirectDraw) return false;
    HWND window = CreateWindowExW(0, L"STATIC", L"FTG test", WS_POPUP, 2, 1, 8, 4,
                                  nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return false;
    WORD data[6][14]{};
    data[1][2] = 0xf800;
    data[1][3] = 0x07e0;
    data[1][4] = 0x001f;
    DDSURFACEDESC frame{};
    frame.dwWidth = 12;
    frame.dwHeight = 6;
    frame.lPitch = sizeof(data[0]);
    frame.lpSurface = data;
    bool ok = false;
    {
        Display display;
        ok = SUCCEEDED(display.Start(window, true, Renderer::DX11, logger)) &&
             display.Draw(frame) == S_OK && display.CheckColors();
    }
    if (ok) {
        Display vkDisplay;
        if (SUCCEEDED(vkDisplay.Start(window, true, Renderer::Vulkan, logger))) {
            for (int i = 0; i < 4 && ok; ++i)
                ok = vkDisplay.Draw(frame) == S_OK && vkDisplay.Present() == S_OK;
            std::puts(ok ? "PASS: Vulkan RGB565 presentation" : "FAIL: Vulkan presentation");
        } else {
            std::puts("SKIP: Vulkan unavailable, using fallback");
        }
    }
    // Implicit-format bitmaps must match the game even on a 32-bit desktop.
    if (ok) {
        WindowDraw draw(Renderer::DX11, logger);
        DDSURFACEDESC bitmap{};
        bitmap.dwSize = sizeof(bitmap);
        bitmap.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
        bitmap.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
        bitmap.dwWidth = 32;
        bitmap.dwHeight = 16;
        ComPtr<IDirectDrawSurface> image;
        DDPIXELFORMAT format{};
        format.dwSize = sizeof(format);
        ok = SUCCEEDED(draw.Start(window, true, original)) &&
            SUCCEEDED(draw.CreateSurface(&bitmap, &image, nullptr)) &&
            SUCCEEDED(image->GetPixelFormat(&format)) && format.dwRGBBitCount == 16 &&
            format.dwGBitMask == 0x07e0;
    }
    DestroyWindow(window);
    return ok;
}
#endif
}
