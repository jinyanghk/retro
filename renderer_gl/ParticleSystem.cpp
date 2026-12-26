// renderer_gl/ParticleSystem.cpp
#include "ParticleSystem.h"
#include <GL/glew.h>
#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>

#include "engine_shaders.h"

static GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, 512, nullptr, log);
        printf("[Particles] shader compile error: %s\n", log);
    }
    return s;
}

void ParticleSystem::Init() {
    // 1. shader
    GLuint vs = compile_shader(GL_VERTEX_SHADER, Shaders::particle_vert);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, Shaders::particle_frag);
    m_shader = glCreateProgram();
    glAttachShader(m_shader, vs);
    glAttachShader(m_shader, fs);
    glLinkProgram(m_shader);
    GLint ok = 0;
    glGetProgramiv(m_shader, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(m_shader, 512, nullptr, log);
        printf("[Particles] link error: %s\n", log);
    }
    glDeleteShader(vs);
    glDeleteShader(fs);

    // 2. 软圆纹理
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
            data[i + 0] = 255;
            data[i + 1] = 255;
            data[i + 2] = 255;
            data[i + 3] = (uint8_t)(a * 255.0f);
        }
    }
    glGenTextures(1, &m_tex);
    glBindTexture(GL_TEXTURE_2D, m_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // 3. VAO/VBO
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);

    const GLsizei stride = 12 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)(0 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(5 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void*)(7 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride, (void*)(11 * sizeof(float)));

    glBindVertexArray(0);

    m_particles.reserve(2048);
}

void ParticleSystem::Shutdown() {
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
    if (m_shader) glDeleteProgram(m_shader);
    if (m_tex) glDeleteTextures(1, &m_tex);
    m_vbo = m_vao = m_shader = m_tex = 0;
    m_particles.clear();
}

void ParticleSystem::Spawn(const Particle& p) {
    if (m_particles.size() >= 4096) return;  // 上限保护
    m_particles.push_back(p);
}

void ParticleSystem::Update(float dt) {
    for (size_t i = 0; i < m_particles.size(); ) {
        Particle& p = m_particles[i];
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

void ParticleSystem::Render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& camPos) {
    (void)camPos;
    if (m_particles.empty()) return;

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

    // 保存当前 GL state
    GLboolean depthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLboolean cull  = glIsEnabled(GL_CULL_FACE);

    glUseProgram(m_shader);
    glUniformMatrix4fv(glGetUniformLocation(m_shader, "uView"), 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(m_shader, "uProj"), 1, GL_FALSE, glm::value_ptr(proj));
    glUniform1i(glGetUniformLocation(m_shader, "uTex"), 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_tex);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);  // 普通 alpha 混合（不是加法）
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(buf.size() * sizeof(float)), buf.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(m_particles.size() * 6));
    glBindVertexArray(0);

    // 恢复 GL state（按进入前的状态）
    if (cull)  glEnable(GL_CULL_FACE);  else glDisable(GL_CULL_FACE);
    if (blend) glEnable(GL_BLEND);      else glDisable(GL_BLEND);
    glDepthMask(depthMask);

    glUseProgram(0);
}

// ============================================================================
// 便捷 spawn
// ============================================================================

static float rnd01() { return (float)(rand() % 10000) / 10000.0f; }

void ParticleSystem::SpawnSpark(const glm::vec3& pos, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.pos = pos + glm::vec3((rnd01() - 0.5f) * 10.0f, 0.0f, (rnd01() - 0.5f) * 10.0f);
        p.vel = glm::vec3((rnd01() - 0.5f) * 200.0f,
                          100.0f + rnd01() * 200.0f,
                          (rnd01() - 0.5f) * 200.0f);
        p.life = 0.2f + rnd01() * 0.3f;
        p.maxLife = p.life;
        p.sizeStart = 4.0f;
        p.sizeEnd = 1.0f;
        p.colorStart[0] = 1.0f; p.colorStart[1] = 0.9f; p.colorStart[2] = 0.5f; p.colorStart[3] = 1.0f;
        p.colorEnd[0]   = 1.0f; p.colorEnd[1]   = 0.4f; p.colorEnd[2]   = 0.1f; p.colorEnd[3]   = 0.0f;
        p.drag = 1.0f;
        p.gravity = -600.0f;
        Spawn(p);
    }
}

void ParticleSystem::SpawnFire(const glm::vec3& pos, const glm::vec3& dir, float scale, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        float spread = 8.0f * scale;
        p.pos = pos + glm::vec3((rnd01() - 0.5f) * spread,
                                (rnd01() - 0.5f) * 4.0f * scale,
                                (rnd01() - 0.5f) * spread);
        p.vel = dir * (50.0f + rnd01() * 40.0f) * scale
              + glm::vec3((rnd01() - 0.5f) * 30.0f * scale,
                          0.0f,
                          (rnd01() - 0.5f) * 30.0f * scale);
        p.life = 0.35f + rnd01() * 0.35f;
        p.maxLife = p.life;
        p.sizeStart = 4.0f * scale;
        p.sizeEnd = 12.0f * scale;
        p.colorStart[0] = 1.0f; p.colorStart[1] = 0.7f; p.colorStart[2] = 0.2f; p.colorStart[3] = 0.7f;
        p.colorEnd[0]   = 0.3f; p.colorEnd[1]   = 0.05f; p.colorEnd[2]   = 0.0f; p.colorEnd[3]   = 0.0f;
        p.drag = 0.6f;
        p.gravity = 25.0f;
        Spawn(p);
    }
}

void ParticleSystem::SpawnSteam(const glm::vec3& pos, const glm::vec3& dir, float scale, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        float spread = 8.0f * scale;
        p.pos = pos + glm::vec3((rnd01() - 0.5f) * spread, 0.0f, (rnd01() - 0.5f) * spread);
        p.vel = dir * (30.0f + rnd01() * 30.0f) * scale
              + glm::vec3((rnd01() - 0.5f) * 20.0f * scale,
                          0.0f,
                          (rnd01() - 0.5f) * 20.0f * scale);
        p.life = 1.0f + rnd01() * 1.0f;
        p.maxLife = p.life;
        p.sizeStart = 12.0f * scale;
        p.sizeEnd = 40.0f * scale;
        p.colorStart[0] = 0.85f; p.colorStart[1] = 0.85f; p.colorStart[2] = 0.9f; p.colorStart[3] = 0.4f;
        p.colorEnd[0]   = 0.85f; p.colorEnd[1]   = 0.85f; p.colorEnd[2]   = 0.9f; p.colorEnd[3]   = 0.0f;
        p.drag = 0.3f;
        p.gravity = 10.0f;
        Spawn(p);
    }
}