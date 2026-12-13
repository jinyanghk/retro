#pragma once
#include <glm/glm.hpp>
#include <vector>

struct Particle {
    glm::vec3 pos;
    glm::vec3 vel;
    glm::vec3 color;
    float life;
    float maxLife;
    float size;
};

class ParticleSystem {
public:
    static ParticleSystem& Instance() {
        static ParticleSystem instance;
        return instance;
    }

    void Init();
    void Update(float dt);
    void Render(const glm::mat4& view, const glm::mat4& projection);

    void SpawnSpark(const glm::vec3& pos, int count = 20);

private:
    ParticleSystem() = default;
    std::vector<Particle> m_particles;
    unsigned int m_VAO = 0, m_VBO = 0;
    unsigned int m_ShaderProgram = 0;
    float randomFloat(float min, float max);
};