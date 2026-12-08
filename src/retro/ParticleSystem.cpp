#include "ParticleSystem.h"
#include <GL/glew.h>
#include <glm/gtc/type_ptr.hpp>
#include <cstdlib>
#include <cstdio>
#include "shaders_generated.h" 


// 简易的 Shader 编译辅助
static GLuint CompileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}

float ParticleSystem::randomFloat(float min, float max) {
    return min + (rand() / (float)RAND_MAX) * (max - min);
}

void ParticleSystem::Init() {
    // 👈 使用生成的 Shader 变量
    GLuint vs = CompileShader(GL_VERTEX_SHADER, Shaders::particle_vert);
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, Shaders::particle_frag);
    
    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);
    
    glDeleteShader(vs);
    glDeleteShader(fs);

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);
    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    
    // 绑定顶点属性
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Particle), (void*)offsetof(Particle, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Particle), (void*)offsetof(Particle, color));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Particle), (void*)offsetof(Particle, size));
    
    glBindVertexArray(0);
    printf("[ParticleSystem] Initialized. Shader ID: %u\n", m_ShaderProgram);
}

void ParticleSystem::SpawnSpark(const glm::vec3& pos, int count) {
    printf("[ParticleSystem] Spawning %d sparks at (%.1f, %.1f, %.1f)\n", count, pos.x, pos.y, pos.z);
    for (int i = 0; i < count; i++) {
        Particle p;
        p.pos = pos;
        p.vel = glm::vec3(randomFloat(-1, 1), randomFloat(0, 2), randomFloat(-1, 1));
        p.vel = glm::normalize(p.vel) * randomFloat(20.0f, 50.0f); // 飞快点
        p.color = glm::vec3(1.0f, randomFloat(0.5f, 1.0f), 0.2f);
        p.maxLife = randomFloat(0.5f, 1.0f);
        p.life = p.maxLife;
        p.size = randomFloat(4.0f, 10.0f); // 大一点才看得见
        m_particles.push_back(p);
    }
}

void ParticleSystem::Update(float dt) {
    for (size_t i = 0; i < m_particles.size(); ) {
        m_particles[i].life -= dt;
        if (m_particles[i].life <= 0) {
            // 👈 核心优化：把当前死亡的粒子用最后一个粒子覆盖，然后删掉最后一个
            m_particles[i] = m_particles.back();
            m_particles.pop_back();
            // 注意：这里不执行 ++i，因为当前位置已经被新粒子填补，需要重新判断
        } else {
            m_particles[i].vel.y -= 9.8f * dt;
            m_particles[i].pos += m_particles[i].vel * dt;
            m_particles[i].size = m_particles[i].size * 0.98f;
            ++i;
        }
    }
}

void ParticleSystem::Render(const glm::mat4& view, const glm::mat4& projection) {
    if (m_particles.empty()) return;

    // 确保所有状态正确
    glEnable(GL_PROGRAM_POINT_SIZE); // 👈 允许 Shader 里写 gl_PointSize
    glUseProgram(m_ShaderProgram);
    glUniformMatrix4fv(glGetUniformLocation(m_ShaderProgram, "uView"), 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(m_ShaderProgram, "uProjection"), 1, GL_FALSE, glm::value_ptr(projection));

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, m_particles.size() * sizeof(Particle), m_particles.data(), GL_DYNAMIC_DRAW);

    // 开启加法混合和深度测试（但不写深度）
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    
    glDrawArrays(GL_POINTS, 0, (GLsizei)m_particles.size());

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}