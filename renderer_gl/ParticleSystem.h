// renderer_gl/ParticleSystem.h
#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

struct Particle {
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

class ParticleSystem {
public:
    void Init();
    void Shutdown();
    void Update(float dt);
    void Render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& camPos);
    void Spawn(const Particle& p);

    void SpawnSpark(const glm::vec3& pos, int count);
    void SpawnFire(const glm::vec3& pos, const glm::vec3& dir, float scale, int count);
    void SpawnSteam(const glm::vec3& pos, const glm::vec3& dir, float scale, int count);

    size_t Count() const { return m_particles.size(); }

private:
    std::vector<Particle> m_particles;
    uint32_t m_vao = 0, m_vbo = 0, m_shader = 0, m_tex = 0;
};