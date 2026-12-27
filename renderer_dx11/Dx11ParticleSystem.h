// renderer_dx11/Dx11ParticleSystem.h
#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

struct Dx11Particle {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    float life = 0.0f;
    float maxLife = 1.0f;
    float sizeStart = 10.0f;
    float sizeEnd = 20.0f;
    float colorStart[4] = {1,1,1,1};
    float colorEnd[4]   = {1,1,1,0};
    float drag = 0.0f;
    float gravity = 0.0f;
};

class Dx11ParticleSystem {
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();
    void Update(float dt);
    void Render(ID3D11Device* device, ID3D11DeviceContext* context,
                const glm::mat4& view, const glm::mat4& proj);

    void SpawnSpark(const glm::vec3& pos, int count);
    void SpawnFire(const glm::vec3& pos, const glm::vec3& dir, float scale, int count);
    void SpawnSteam(const glm::vec3& pos, const glm::vec3& dir, float scale, int count);

    size_t Count() const { return m_particles.size(); }

private:
    void Spawn(const Dx11Particle& p);

    std::vector<Dx11Particle> m_particles;

    ComPtr<ID3D11VertexShader> m_vs;
    ComPtr<ID3D11PixelShader>  m_ps;
    ComPtr<ID3D11InputLayout>  m_layout;
    ComPtr<ID3D11Buffer>       m_vb;
    ComPtr<ID3D11Texture2D>    m_tex;
    ComPtr<ID3D11ShaderResourceView> m_srv;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11BlendState>   m_blend;
    ComPtr<ID3D11DepthStencilState> m_dss;
    ComPtr<ID3D11RasterizerState>   m_rast;

    struct CB {
        glm::mat4 uView;
        glm::mat4 uProj;
    };
    ComPtr<ID3D11Buffer> m_cb;

    uint32_t m_vbCapacity = 0;
};