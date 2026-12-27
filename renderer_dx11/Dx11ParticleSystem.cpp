// renderer_dx11/Dx11ParticleSystem.cpp
#include "Dx11ParticleSystem.h"
#include "dx11_shaders.h"
#include <d3dcompiler.h>
#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <cstring>

static float rnd01() { return (float)(rand() % 10000) / 10000.0f; }

bool Dx11ParticleSystem::Init(ID3D11Device* device, ID3D11DeviceContext* context) {
    // 1. 编译 shader
    ComPtr<ID3DBlob> vsBlob, psBlob, err;
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_PACK_MATRIX_COLUMN_MAJOR;
    if (FAILED(D3DCompile(Shaders::particle_hlsl, strlen(Shaders::particle_hlsl), nullptr, nullptr, nullptr,
                          "VS", "vs_5_0", flags, 0, &vsBlob, &err))) {
        if (err) printf("[Dx11Particles] VS error: %s\n", (const char*)err->GetBufferPointer());
        return false;
    }
    if (FAILED(D3DCompile(Shaders::particle_hlsl, strlen(Shaders::particle_hlsl), nullptr, nullptr, nullptr,
                          "PS", "ps_5_0", flags, 0, &psBlob, &err))) {
        if (err) printf("[Dx11Particles] PS error: %s\n", (const char*)err->GetBufferPointer());
        return false;
    }
    if (FAILED(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vs))) return false;
    if (FAILED(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_ps))) return false;

    // 2. InputLayout: pos3 + corner2 + uv2 + color4 + size1 = 12 floats, stride 48
    D3D11_INPUT_ELEMENT_DESC elems[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT,    0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT,       0, 44, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(device->CreateInputLayout(elems, 5, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_layout))) return false;

    // 3. 软圆纹理（64x64 RGBA）
    const int S = 64;
    std::vector<uint8_t> data(S * S * 4);
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            float dx = (x + 0.5f) / S * 2.0f - 1.0f;
            float dy = (y + 0.5f) / S * 2.0f - 1.0f;
            float r = std::sqrt(dx * dx + dy * dy);
            float a = std::max(0.0f, 1.0f - r);
            a = a * a;
            size_t i = (size_t)(y * S + x) * 4;
            data[i + 0] = 255; data[i + 1] = 255; data[i + 2] = 255;
            data[i + 3] = (uint8_t)(a * 255.0f);
        }
    }
    D3D11_TEXTURE2D_DESC td{};
    td.Width = S; td.Height = S; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd{};
    sd.pSysMem = data.data();
    sd.SysMemPitch = S * 4;
    if (FAILED(device->CreateTexture2D(&td, &sd, &m_tex))) return false;
    if (FAILED(device->CreateShaderResourceView(m_tex.Get(), nullptr, &m_srv))) return false;

    // 4. Sampler
    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&samp, &m_sampler))) return false;

    // 5. Blend: 普通 alpha（SRC_ALPHA, INV_SRC_ALPHA）
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&bd, &m_blend))) return false;

    // 6. Depth: 写关闭、比较 LESS_EQUAL
    D3D11_DEPTH_STENCIL_DESC dsd{};
    dsd.DepthEnable = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (FAILED(device->CreateDepthStencilState(&dsd, &m_dss))) return false;

    // 7. Rasterizer: 无剔除
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&rd, &m_rast))) return false;

    // 8. CB
    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(CB);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&cbd, nullptr, &m_cb))) return false;

    m_particles.reserve(2048);
    return true;
}

void Dx11ParticleSystem::Shutdown() {
    m_particles.clear();
    m_vb.Reset(); m_cb.Reset(); m_layout.Reset();
    m_vs.Reset(); m_ps.Reset();
    m_srv.Reset(); m_tex.Reset();
    m_sampler.Reset(); m_blend.Reset(); m_dss.Reset(); m_rast.Reset();
    m_vbCapacity = 0;
}

void Dx11ParticleSystem::Spawn(const Dx11Particle& p) {
    if (m_particles.size() >= 4096) return;
    m_particles.push_back(p);
}

void Dx11ParticleSystem::Update(float dt) {
    for (size_t i = 0; i < m_particles.size(); ) {
        Dx11Particle& p = m_particles[i];
        p.life -= dt;
        if (p.life <= 0.0f) {
            m_particles[i] = m_particles.back();
            m_particles.pop_back();
            continue;
        }
        p.vel *= (1.0f - p.drag * dt);
        p.vel.y += p.gravity * dt;
        p.pos += p.vel * dt;
        ++i;
    }
}

void Dx11ParticleSystem::Render(ID3D11Device* device, ID3D11DeviceContext* context,
                                const glm::mat4& view, const glm::mat4& proj) {
    if (m_particles.empty()) return;

    // 1. 构建顶点缓冲（每粒子 6 顶点，每顶点 12 float）
    std::vector<float> buf;
    buf.reserve(m_particles.size() * 6 * 12);

    static const float corners[6][2] = {
        {-1,-1}, {1,-1}, {1,1},
        {-1,-1}, {1,1}, {-1,1},
    };
    static const float uvs[6][2] = {
        {0,0}, {1,0}, {1,1},
        {0,0}, {1,1}, {0,1},
    };

    for (const auto& p : m_particles) {
        float t = 1.0f - (p.life / std::max(p.maxLife, 0.001f));
        float size = p.sizeStart + (p.sizeEnd - p.sizeStart) * t;
        float r = p.colorStart[0] + (p.colorEnd[0] - p.colorStart[0]) * t;
        float g = p.colorStart[1] + (p.colorEnd[1] - p.colorStart[1]) * t;
        float b = p.colorStart[2] + (p.colorEnd[2] - p.colorStart[2]) * t;
        float a = p.colorStart[3] + (p.colorEnd[3] - p.colorStart[3]) * t;

        for (int k = 0; k < 6; ++k) {
            buf.push_back(p.pos.x);
            buf.push_back(p.pos.y);
            buf.push_back(p.pos.z);
            buf.push_back(corners[k][0]);
            buf.push_back(corners[k][1]);
            buf.push_back(uvs[k][0]);
            buf.push_back(uvs[k][1]);
            buf.push_back(r);
            buf.push_back(g);
            buf.push_back(b);
            buf.push_back(a);
            buf.push_back(size);
        }
    }

    // 2. VB 扩容
    UINT vbBytes = (UINT)(buf.size() * sizeof(float));
    if (!m_vb || m_vbCapacity < vbBytes) {
        m_vb.Reset();
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = vbBytes;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_vb))) return;
        m_vbCapacity = vbBytes;
    }

    D3D11_MAPPED_SUBRESOURCE ms{};
    if (SUCCEEDED(context->Map(m_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
        memcpy(ms.pData, buf.data(), vbBytes);
        context->Unmap(m_vb.Get(), 0);
    }

    // 3. CB
    CB cb{};
    cb.uView = view;
    cb.uProj = proj;
    if (SUCCEEDED(context->Map(m_cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
        memcpy(ms.pData, &cb, sizeof(cb));
        context->Unmap(m_cb.Get(), 0);
    }

    // 4. 状态
    UINT stride = 12 * sizeof(float);
    UINT offset = 0;
    ID3D11Buffer* vb = m_vb.Get();
    context->IASetInputLayout(m_layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);

    context->VSSetShader(m_vs.Get(), nullptr, 0);
    context->PSSetShader(m_ps.Get(), nullptr, 0);
    ID3D11Buffer* cbs[] = { m_cb.Get() };
    context->VSSetConstantBuffers(0, 1, cbs);
    ID3D11SamplerState* samplers[] = { m_sampler.Get() };
    context->PSSetSamplers(0, 1, samplers);
    ID3D11ShaderResourceView* srvs[] = { m_srv.Get() };
    context->PSSetShaderResources(0, 1, srvs);

    context->OMSetBlendState(m_blend.Get(), nullptr, 0xFFFFFFFF);
    context->OMSetDepthStencilState(m_dss.Get(), 0);
    context->RSSetState(m_rast.Get());

    // 5. 画
    context->Draw((UINT)(m_particles.size() * 6), 0);
}

void Dx11ParticleSystem::SpawnSpark(const glm::vec3& pos, int count) {
    for (int i = 0; i < count; ++i) {
        Dx11Particle p;
        p.pos = pos + glm::vec3((rnd01() - 0.5f) * 10.0f, 0.0f, (rnd01() - 0.5f) * 10.0f);
        p.vel = glm::vec3((rnd01() - 0.5f) * 200.0f, 100.0f + rnd01() * 200.0f, (rnd01() - 0.5f) * 200.0f);
        p.life = 0.2f + rnd01() * 0.3f;
        p.maxLife = p.life;
        p.sizeStart = 4.0f; p.sizeEnd = 1.0f;
        p.colorStart[0]=1; p.colorStart[1]=0.9f; p.colorStart[2]=0.5f; p.colorStart[3]=1;
        p.colorEnd[0]=1; p.colorEnd[1]=0.4f; p.colorEnd[2]=0.1f; p.colorEnd[3]=0;
        p.drag = 1.0f; p.gravity = -600.0f;
        Spawn(p);
    }
}

void Dx11ParticleSystem::SpawnFire(const glm::vec3& pos, const glm::vec3& dir, float scale, int count) {
    for (int i = 0; i < count; ++i) {
        Dx11Particle p;
        float spread = 6.0f * scale;
        p.pos = pos + glm::vec3((rnd01()-0.5f)*spread, (rnd01()-0.5f)*3.0f*scale, (rnd01()-0.5f)*spread);
        p.vel = dir * (80.0f + rnd01()*60.0f) * scale
              + glm::vec3((rnd01()-0.5f)*25.0f*scale, 0.0f, (rnd01()-0.5f)*25.0f*scale);
        p.life = 0.35f + rnd01()*0.35f;
        p.maxLife = p.life;
        p.sizeStart = 4.0f * scale; p.sizeEnd = 12.0f * scale;
        p.colorStart[0]=1; p.colorStart[1]=0.7f; p.colorStart[2]=0.2f; p.colorStart[3]=0.7f;
        p.colorEnd[0]=0.3f; p.colorEnd[1]=0.05f; p.colorEnd[2]=0; p.colorEnd[3]=0;
        p.drag = 0.5f; p.gravity = 40.0f;
        Spawn(p);
    }
}

void Dx11ParticleSystem::SpawnSteam(const glm::vec3& pos, const glm::vec3& dir, float scale, int count) {
    for (int i = 0; i < count; ++i) {
        Dx11Particle p;
        float spread = 8.0f * scale;
        p.pos = pos + glm::vec3((rnd01()-0.5f)*spread, 0.0f, (rnd01()-0.5f)*spread);
        p.vel = dir * (30.0f + rnd01()*30.0f) * scale
              + glm::vec3((rnd01()-0.5f)*20.0f*scale, 0.0f, (rnd01()-0.5f)*20.0f*scale);
        p.life = 1.0f + rnd01()*1.0f;
        p.maxLife = p.life;
        p.sizeStart = 12.0f * scale; p.sizeEnd = 40.0f * scale;
        p.colorStart[0]=0.85f; p.colorStart[1]=0.85f; p.colorStart[2]=0.9f; p.colorStart[3]=0.4f;
        p.colorEnd[0]=0.85f; p.colorEnd[1]=0.85f; p.colorEnd[2]=0.9f; p.colorEnd[3]=0;
        p.drag = 0.3f; p.gravity = 10.0f;
        Spawn(p);
    }
}