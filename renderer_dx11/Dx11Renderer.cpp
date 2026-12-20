// renderer_dx11/Dx11Renderer.cpp
#include "IRenderer.h"
#include "IConsole.h"
#include "RetroAPI.h"
#include "Dx11TextureCache.h"
#include "dx11_shaders.h"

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
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include "imgui_impl_sdl2.h"
#include "imgui_impl_dx11.h"
#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstring>
#include <cstdio>
#include <algorithm>

using Microsoft::WRL::ComPtr;

// 与 world.hlsl 的 cbuffer PerFrame 对齐（16 字节对齐）
struct alignas(16) WorldCB {
    glm::mat4 uMVP;
    glm::mat4 uModel;
    int uAlphaTest;
    int _pad[3];
};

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
        if (!CreateDepthResources()) return false;
        if (!CreateStates()) return false;
        if (!CreateWhiteTexture()) return false;
        if (!CreateWorldPipeline()) return false;
        if (!CreateCBSlots()) return false;
        if (!InitImGui()) return false;

        Dx11TextureCache::Init(m_device.Get(), m_context.Get());
        Dx11TextureCache::SetRoot(m_gameRoot.c_str());

        std::cout << "[Dx11Renderer] Initialized (Direct3D 11, world + ImGui).\n";
        return true;
    }

    void Shutdown() override {
        ShutdownImGui();
        m_vsWorld.Reset(); m_psWorld.Reset();
        m_inputLayout.Reset();
        m_cbWorld.Reset();
        m_sampler.Reset();
        m_whiteSRV.Reset(); m_whiteTex.Reset();
        m_rastState.Reset();
        m_dsv.Reset(); m_depthTex.Reset();
        if (m_mapVB) m_mapVB.Reset();
        if (m_mapIB) m_mapIB.Reset();
        m_materialGroups.clear();
        m_rtv.Reset();
        m_swapChain.Reset();
        m_context.Reset();
        m_device.Reset();
        Dx11TextureCache::Shutdown();
    }

    void SetGameRoot(const char* gameRoot) override {
        m_gameRoot = gameRoot ? gameRoot : "";
        Dx11TextureCache::SetRoot(m_gameRoot.c_str());
    }

    void SetConsole(IConsole* console) override { m_console = console; }

    void SetCamera(const float view[16], const float proj[16], const float pos[3]) override {
        if (view) {
            memcpy(&m_view, view, sizeof(float) * 16);
        }
        if (proj) {
            memcpy(&m_proj, proj, sizeof(float) * 16);
            // DX11 NDC Y 向上，视口 Y 向下；GL proj 是 Y 向上，翻 Y 让画面正
            //m_proj[1][1] *= -1.0f;
        }
        if (pos) m_camPos = glm::vec3(pos[0], pos[1], pos[2]);
        m_mvp = m_proj * m_view;
    }

    void SubmitMap(const float* verts, uint32_t nv,
                   const uint32_t* indices, uint32_t ni,
                   const MapMaterialGroupPOD* groups, uint32_t groupCount) override {
        if (!verts || nv == 0 || !indices || ni == 0) return;
        if (m_hasMap) return;

        m_mapVertexCount = nv;
        m_mapIndexCount  = ni;

        // VB：stride 11 float
        D3D11_BUFFER_DESC bd{};
        bd.Usage = D3D11_USAGE_IMMUTABLE;
        bd.ByteWidth = nv * 11 * sizeof(float);
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA sd{};
        sd.pSysMem = verts;
        if (FAILED(m_device->CreateBuffer(&bd, &sd, &m_mapVB))) return;

        // IB
        D3D11_BUFFER_DESC ibd{};
        ibd.Usage = D3D11_USAGE_IMMUTABLE;
        ibd.ByteWidth = ni * sizeof(uint32_t);
        ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA isd{};
        isd.pSysMem = indices;
        if (FAILED(m_device->CreateBuffer(&ibd, &isd, &m_mapIB))) return;

        // 材质组：P1 先用白 SRV（DX11TextureCache 在 P2 补）
        for (uint32_t i = 0; i < groupCount; ++i) {
            MapGroup g;
            g.indexOffset = groups[i].indexOffset;
            g.indexCount  = groups[i].indexCount;
            g.srv         = Dx11TextureCache::GetTexture(groups[i].name);   // ← 替换 m_whiteSRV.Get()
            m_materialGroups.push_back(g);
        }

        m_hasMap = true;
        std::cout << "[Dx11Renderer] Uploaded map: " << nv << " verts, "
                  << ni << " indices, " << groupCount << " material groups.\n";
    }

    void SubmitEntities(const GameRenderBoxPOD* boxes, uint32_t count) override {
        m_renderBoxes.assign(boxes, boxes + count);
    }

    void SubmitDebugLines(const DebugLine* lines, uint32_t count) override {
        m_debugLines.assign(lines, lines + count);
    }

    void SubmitStaticModels(const StaticModelDrawItem*, uint32_t) override {}
    void SubmitGameSnapshot(const GameRenderSnapshotPOD* snap) override {
        if (snap) m_weaponSnapshot = *snap;
    }
    void ProcessImGuiEvent(void* nativeEvent) override {
        if (nativeEvent) ImGui_ImplSDL2_ProcessEvent((SDL_Event*)nativeEvent);
    }
    void SetPlayerHealth(float health) override { m_playerHealth = health; }
    void SubmitImGui(void*) override {}
    void SpawnSpark(const float[3], int) override {}
    void UpdateParticles(float) override {}

    void BeginFrame(int width, int height) override {
        if (width <= 0 || height <= 0 || !m_context) return;

        UINT uw = static_cast<UINT>(width);
        UINT uh = static_cast<UINT>(height);
        if (uw != m_width || uh != m_height) {
            m_width = uw; m_height = uh;
            m_context->OMSetRenderTargets(0, nullptr, nullptr);
            m_rtv.Reset(); m_dsv.Reset(); m_depthTex.Reset();
            m_swapChain->ResizeBuffers(0, m_width, m_height, DXGI_FORMAT_UNKNOWN, 0);
            CreateBackbufferRTV();
            CreateDepthResources();
        }

        D3D11_VIEWPORT vp{ 0.0f, 0.0f, (float)m_width, (float)m_height, 0.0f, 1.0f };
        m_context->RSSetViewports(1, &vp);
        m_context->RSSetState(m_rastState.Get());

        ID3D11RenderTargetView* rtv = m_rtv.Get();
        ID3D11DepthStencilView* dsv = m_dsv.Get();
        m_context->OMSetRenderTargets(1, &rtv, dsv);

        const float clearColor[4] = { 0.2f, 0.2f, 0.2f, 1.0f };
        m_context->ClearRenderTargetView(m_rtv.Get(), clearColor);
        m_context->ClearDepthStencilView(m_dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

        // ImGui 帧开始
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // Debug 窗 + 控制台 + 准星/HP（和 GL 版一致）
        ImGui::Begin("Debug Window");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Camera Pos: %.1f, %.1f, %.1f", m_camPos.x, m_camPos.y, m_camPos.z);
        if (m_hasMap) ImGui::Text("Map Indices: %u", m_mapIndexCount);
        ImGui::End();

        if (m_console && m_console->IsVisible()) {
            ImGui::SetNextWindowSize(ImVec2(width * 0.8f, height * 0.4f), ImGuiCond_FirstUseEver);
            ImGui::Begin("Console");
            int count = m_console->GetLogCount();
            for (int i = 0; i < count; ++i) ImGui::TextUnformatted(m_console->GetLogLine(i));
            ImGui::Separator();
            ImGui::Text("> %s", m_console->GetInputBuffer());
            ImGui::End();
        }

        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        float cx = width * 0.5f, cy = height * 0.5f;
        ImU32 crossColor = IM_COL32(50, 255, 50, 255);
        dl->AddLine(ImVec2(cx - 8, cy), ImVec2(cx + 8, cy), crossColor, 2.0f);
        dl->AddLine(ImVec2(cx, cy - 8), ImVec2(cx, cy + 8), crossColor, 2.0f);
        char hpText[32];
        snprintf(hpText, sizeof(hpText), "HP: %.0f", m_playerHealth);
        dl->AddText(ImVec2(24.0f, height - 42.0f), IM_COL32(255, 50, 50, 255), hpText);
    }

    void EndFrame() override {
        if (!m_context) return;

        // 1. 地图
        if (m_hasMap && m_mapVB && m_mapIB) {
            // 更新 cbuffer
            WorldCB cb{};
            cb.uMVP = m_mvp;
            cb.uModel = glm::mat4(1.0f);
            cb.uAlphaTest = 0;
            D3D11_MAPPED_SUBRESOURCE ms{};
            if (SUCCEEDED(m_context->Map(m_cbWorld.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
                memcpy(ms.pData, &cb, sizeof(cb));
                m_context->Unmap(m_cbWorld.Get(), 0);
            }

            m_context->IASetInputLayout(m_inputLayout.Get());
            m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            UINT stride = 11 * sizeof(float);
            UINT offset = 0;
            ID3D11Buffer* vb = m_mapVB.Get();
            ID3D11Buffer* ib = m_mapIB.Get();
            m_context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
            m_context->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);

            m_context->VSSetShader(m_vsWorld.Get(), nullptr, 0);
            m_context->PSSetShader(m_psWorld.Get(), nullptr, 0);
            ID3D11Buffer* cbs[] = { m_cbWorld.Get() };
            m_context->VSSetConstantBuffers(0, 1, cbs);
            m_context->PSSetConstantBuffers(0, 1, cbs);
            ID3D11SamplerState* samplers[] = { m_sampler.Get() };
            m_context->PSSetSamplers(0, 1, samplers);

            for (const auto& g : m_materialGroups) {
                ID3D11ShaderResourceView* srv = g.srv ? g.srv : m_whiteSRV.Get();
                m_context->PSSetShaderResources(0, 1, &srv);
                m_context->DrawIndexed(g.indexCount, g.indexOffset, 0);
            }
        }

        // 2. 调试线（ImGui 屏幕空间，和 GL 版一致）
        if (!m_debugLines.empty()) {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            for (const auto& l : m_debugLines) {
                ImVec2 a, b;
                if (WorldToScreen(l.a, m_view, m_proj, m_width, m_height, a) &&
                    WorldToScreen(l.b, m_view, m_proj, m_width, m_height, b)) {
                    ImU32 color = IM_COL32((int)(l.color[0]*255), (int)(l.color[1]*255), (int)(l.color[2]*255), 255);
                    fg->AddLine(a, b, color, 2.0f);
                }
            }
        }

        // 3. ImGui
        ImGui::Render();
        // 关深度、开 alpha 混合
        m_context->OMSetDepthStencilState(m_dssNoDepth.Get(), 0);
        m_context->OMSetBlendState(m_bsAlpha.Get(), nullptr, 0xFFFFFFFF);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        m_context->OMSetDepthStencilState(nullptr, 0);
        m_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);

        // 4. Present
        if (m_swapChain) m_swapChain->Present(1, 0);

    }

private:
    bool CreateBackbufferRTV() {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) return false;
        return SUCCEEDED(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_rtv));
    }

    bool CreateDepthResources() {
        D3D11_TEXTURE2D_DESC dtd{};
        dtd.Width = m_width; dtd.Height = m_height;
        dtd.MipLevels = 1; dtd.ArraySize = 1;
        dtd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        dtd.SampleDesc.Count = 1;
        dtd.Usage = D3D11_USAGE_DEFAULT;
        dtd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(m_device->CreateTexture2D(&dtd, nullptr, &m_depthTex))) return false;
        return SUCCEEDED(m_device->CreateDepthStencilView(m_depthTex.Get(), nullptr, &m_dsv));
    }

    bool CreateStates() {
        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;   // 和 GL 版一致先关剔除
        rd.DepthClipEnable = TRUE;
        if (FAILED(m_device->CreateRasterizerState(&rd, &m_rastState))) return false;

        D3D11_DEPTH_STENCIL_DESC dsd{};
        dsd.DepthEnable = TRUE;
        dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        dsd.DepthFunc = D3D11_COMPARISON_LESS;
        // 默认深度状态（地图/模型）
        if (FAILED(m_device->CreateDepthStencilState(&dsd, &m_dssDefault))) return false;

        dsd.DepthEnable = FALSE; dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        if (FAILED(m_device->CreateDepthStencilState(&dsd, &m_dssNoDepth))) return false;

        D3D11_BLEND_DESC bd{};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(m_device->CreateBlendState(&bd, &m_bsAlpha))) return false;

        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(m_device->CreateSamplerState(&sd, &m_sampler))) return false;

        return true;
    }

    bool CreateWhiteTexture() {
        uint32_t white = 0xFFFFFFFF;
        D3D11_TEXTURE2D_DESC td{};
        td.Width = 1; td.Height = 1; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA sd{};
        sd.pSysMem = &white;
        sd.SysMemPitch = 4;
        if (FAILED(m_device->CreateTexture2D(&td, &sd, &m_whiteTex))) return false;
        return SUCCEEDED(m_device->CreateShaderResourceView(m_whiteTex.Get(), nullptr, &m_whiteSRV));
    }

    bool CompileShader(const char* src, const char* entry, const char* profile, ComPtr<ID3DBlob>& outBlob) {
        ComPtr<ID3DBlob> err;
        UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_PACK_MATRIX_COLUMN_MAJOR;
        HRESULT hr = D3DCompile(src, strlen(src), nullptr, nullptr, nullptr,
                                entry, profile, flags, 0, &outBlob, &err);
        if (FAILED(hr)) {
            if (err) std::cerr << "[Dx11Renderer] Shader compile error (" << entry << "): "
                               << (const char*)err->GetBufferPointer() << "\n";
            return false;
        }
        return true;
    }

    bool CreateWorldPipeline() {
        ComPtr<ID3DBlob> vsBlob, psBlob;
        if (!CompileShader(kWorldHlsl, "VS", "vs_5_0", vsBlob)) return false;
        if (!CompileShader(kWorldHlsl, "PS", "ps_5_0", psBlob)) return false;
        if (FAILED(m_device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vsWorld))) return false;
        if (FAILED(m_device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_psWorld))) return false;

        D3D11_INPUT_ELEMENT_DESC elems[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        return SUCCEEDED(m_device->CreateInputLayout(elems, 4,
            vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_inputLayout));
    }

    bool CreateCBSlots() {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(WorldCB);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        return SUCCEEDED(m_device->CreateBuffer(&bd, nullptr, &m_cbWorld));
    }

    bool InitImGui() {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGui::StyleColorsDark();
        float scale = ImGui_ImplSDL2_GetContentScaleForDisplay(0);
        ImGuiStyle& style = ImGui::GetStyle();
        style.ScaleAllSizes(scale);
        style.FontScaleDpi = scale;

        ImGui_ImplSDL2_InitForD3D(m_window);
        return ImGui_ImplDX11_Init(m_device.Get(), m_context.Get());
    }

    void ShutdownImGui() {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
    }

    bool WorldToScreen(const float world[3], const glm::mat4& view, const glm::mat4& proj,
                       int width, int height, ImVec2& out) {
        glm::vec4 clip = proj * view * glm::vec4(world[0], world[1], world[2], 1.0f);
        if (clip.w <= 0.0f) return false;
        glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (ndc.z < -1.0f || ndc.z > 1.0f) return false;
        out.x = (ndc.x * 0.5f + 0.5f) * width;
        out.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * height;
        return true;
    }

    struct MapGroup {
        uint32_t indexOffset = 0;
        uint32_t indexCount = 0;
        ID3D11ShaderResourceView* srv = nullptr;
    };

    SDL_Window* m_window = nullptr;
    std::string m_gameRoot;
    IConsole*   m_console = nullptr;
    UINT        m_width = 1280, m_height = 720;

    ComPtr<ID3D11Device>           m_device;
    ComPtr<ID3D11DeviceContext>    m_context;
    ComPtr<IDXGISwapChain>         m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_rtv;
    ComPtr<ID3D11Texture2D>        m_depthTex;
    ComPtr<ID3D11DepthStencilView> m_dsv;

    ComPtr<ID3D11RasterizerState>     m_rastState;
    ComPtr<ID3D11DepthStencilState>   m_dssDefault;
    ComPtr<ID3D11DepthStencilState>   m_dssNoDepth;
    ComPtr<ID3D11BlendState>          m_bsAlpha;
    ComPtr<ID3D11SamplerState>        m_sampler;

    ComPtr<ID3D11VertexShader> m_vsWorld;
    ComPtr<ID3D11PixelShader>  m_psWorld;
    ComPtr<ID3D11InputLayout>  m_inputLayout;
    ComPtr<ID3D11Buffer>       m_cbWorld;

    ComPtr<ID3D11Texture2D>          m_whiteTex;
    ComPtr<ID3D11ShaderResourceView> m_whiteSRV;

    ComPtr<ID3D11Buffer> m_mapVB, m_mapIB;
    uint32_t m_mapVertexCount = 0, m_mapIndexCount = 0;
    bool m_hasMap = false;
    std::vector<MapGroup> m_materialGroups;

    glm::mat4 m_view{1.0f}, m_proj{1.0f}, m_mvp{1.0f};
    glm::vec3 m_camPos{0.0f};

    std::vector<GameRenderBoxPOD> m_renderBoxes;
    std::vector<DebugLine> m_debugLines;
    GameRenderSnapshotPOD m_weaponSnapshot;
    float m_playerHealth = 100.0f;
};

extern "C" RETRO_API IRenderer* CreateRenderer() { return new Dx11RendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer* p) { delete p; }