// renderer_dx11/Dx11Renderer.cpp
#include "IRenderer.h"
#include "IConsole.h"
#include "RetroAPI.h"

#ifdef _MSC_VER
#include "SDL.h"
#include "SDL_syswm.h"
#else
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <iostream>
#include <string>

using Microsoft::WRL::ComPtr;

class Dx11RendererImpl : public IRenderer {
public:
    bool Init(void* sdlWindow) override {
        m_window = static_cast<SDL_Window*>(sdlWindow);
        if (!m_window) return false;

        SDL_SysWMinfo wmInfo{};
        SDL_VERSION(&wmInfo.version);
        if (!SDL_GetWindowWMInfo(m_window, &wmInfo)) {
            std::cerr << "[Dx11Renderer] SDL_GetWindowWMInfo failed.\n";
            return false;
        }
        HWND hwnd = wmInfo.info.win.window;

        int w = 1280, h = 720;
        SDL_GetWindowSize(m_window, &w, &h);
        m_width  = static_cast<UINT>(w > 0 ? w : 1280);
        m_height = static_cast<UINT>(h > 0 ? h : 720);

        DXGI_SWAP_CHAIN_DESC scd{};
        scd.BufferCount       = 2;
        scd.BufferDesc.Width  = m_width;
        scd.BufferDesc.Height = m_height;
        scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        scd.BufferUsage       = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.OutputWindow      = hwnd;
        scd.SampleDesc.Count  = 1;
        scd.Windowed          = TRUE;
        scd.SwapEffect        = DXGI_SWAP_EFFECT_DISCARD;

        D3D_FEATURE_LEVEL featureLevel{};
        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            nullptr, 0, D3D11_SDK_VERSION,
            &scd, &m_swapChain, &m_device, &featureLevel, &m_context);

        if (FAILED(hr)) {
            std::cerr << "[Dx11Renderer] D3D11CreateDeviceAndSwapChain failed.\n";
            return false;
        }

        if (!CreateBackbufferRTV()) return false;

        std::cout << "[Dx11Renderer] Initialized skeleton (Direct3D 11).\n";
        return true;
    }

    void Shutdown() override {
        m_rtv.Reset();
        m_swapChain.Reset();
        m_context.Reset();
        m_device.Reset();
    }

    void SetGameRoot(const char* gameRoot) override { m_gameRoot = gameRoot ? gameRoot : ""; }
    void SetConsole(IConsole* console) override { m_console = console; }
    void SetCamera(const float[16], const float[16], const float[3]) override {}
    void SubmitMap(const float*, uint32_t, const uint32_t*, uint32_t, const MapMaterialGroupPOD*, uint32_t) override {}
    void SubmitEntities(const GameRenderBoxPOD*, uint32_t) override {}
    void SubmitDebugLines(const DebugLine*, uint32_t) override {}
    void SubmitStaticModels(const StaticModelDrawItem*, uint32_t) override {}
    void SubmitGameSnapshot(const GameRenderSnapshotPOD*) override {}
    void ProcessImGuiEvent(void*) override {}
    void SetPlayerHealth(float) override {}
    void SubmitImGui(void*) override {}
    void SpawnSpark(const float[3], int) override {}
    void UpdateParticles(float) override {}

    void BeginFrame(int width, int height) override {
        if (width <= 0 || height <= 0 || !m_context) return;

        UINT uw = static_cast<UINT>(width);
        UINT uh = static_cast<UINT>(height);
        if (uw != m_width || uh != m_height) {
            m_width  = uw;
            m_height = uh;
            m_context->OMSetRenderTargets(0, nullptr, nullptr);
            m_rtv.Reset();
            m_swapChain->ResizeBuffers(0, m_width, m_height, DXGI_FORMAT_UNKNOWN, 0);
            CreateBackbufferRTV();
        }

        D3D11_VIEWPORT vp{ 0.0f, 0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f };
        m_context->RSSetViewports(1, &vp);
        m_context->OMSetRenderTargets(1, m_rtv.GetAddressOf(), nullptr);

        const float clearColor[4] = { 0.45f, 0.62f, 0.82f, 1.0f };
        m_context->ClearRenderTargetView(m_rtv.Get(), clearColor);
    }

    void EndFrame() override {
        if (m_swapChain) {
            m_swapChain->Present(1, 0);
        }
    }

private:
    bool CreateBackbufferRTV() {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) return false;
        return SUCCEEDED(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_rtv));
    }

    SDL_Window* m_window = nullptr;
    std::string m_gameRoot;
    IConsole*   m_console = nullptr;
    UINT        m_width   = 1280;
    UINT        m_height  = 720;

    ComPtr<ID3D11Device>           m_device;
    ComPtr<ID3D11DeviceContext>    m_context;
    ComPtr<IDXGISwapChain>         m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_rtv;
};

extern "C" RETRO_API IRenderer* CreateRenderer() { return new Dx11RendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer* p) { delete p; }
