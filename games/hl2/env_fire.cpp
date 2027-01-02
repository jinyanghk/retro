// games/hl2/env_fire.cpp
#include "env_fire.h"
#include "World.h"
#include "EngineContext.h"
#include "IRenderer.h"

#include <cstdlib>

void env_fire::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    m_burning = (sf & 1) != 0;       // 1 = Start On
    m_health  = data.GetFloat("health", 30.0f);
    m_fireSize = data.GetFloat("firesize", 32.0f);
}

void env_fire::Think(World& world, float dt) {
    Entity::Think(world, dt);
    if (!m_enabled || !m_burning) return;
    if (!m_ctx || !m_ctx->renderer) return;

    m_spawnAccum += dt;
    if (m_spawnAccum < 0.033f) return;  // ~30/秒
    m_spawnAccum = 0.0f;

    float pos[3] = { m_position.x, m_position.y + 8.0f, m_position.z };
    float dir[3] = { 0.0f, 1.0f, 0.0f };
    float scale = m_fireSize / 32.0f;
    if (scale < 0.3f) scale = 0.3f;
    if (scale > 3.0f) scale = 3.0f;
    m_ctx->renderer->SpawnParticleEffect(ParticleEffect::Fire, pos, dir, scale, 1);
}

void env_fire::AcceptInput(World& world, const std::string& inputName,
                           Entity* activator, const std::string& param) {
    if (inputName == "StartFire") {
        if (!m_burning) {
            m_burning = true;
            printf("[env_fire] %s StartFire (was %d)\n", m_targetname.c_str(), m_burning);
            FireOutput(world, "OnIgnited", activator);
        }
        return;
    }
    if (inputName == "Extinguish") {
        if (m_burning) {
            m_burning = false;
            printf("[env_fire] %s Extinguish (was %d)\n", m_targetname.c_str(), m_burning);
            FireOutput(world, "OnExtinguished", activator);
        }
        return;
    }
    if (inputName == "Toggle") {
        if (m_burning) AcceptInput(world, "Extinguish", activator, param);
        else AcceptInput(world, "StartFire", activator, param);
        return;
    }
    if (inputName == "SetFireSize") {
        m_fireSize = (float)std::atof(param.c_str());
        return;
    }

    if (inputName == "Enable")  { m_enabled = true;  return; }
    if (inputName == "Disable") { m_enabled = false; if (m_burning) { m_burning = false; FireOutput(world, "OnExtinguished", activator); } return; }

    Entity::AcceptInput(world, inputName, activator, param);
}

bool env_fire::IsDynamicLight(float outPos[3], float outColor[3],
                              float& outRadius, float& outIntensity) const {
    if (!m_burning) return false;
    outPos[0] = m_position.x;
    outPos[1] = m_position.y + 16.0f;
    outPos[2] = m_position.z;
    outColor[0] = 1.0f;
    outColor[1] = 0.55f;
    outColor[2] = 0.2f;
    outRadius = 200.0f;
    outIntensity = 1.2f;
    return true;
}