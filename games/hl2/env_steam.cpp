// games/hl2/env_steam.cpp
#include "env_steam.h"
#include "World.h"
#include "EngineContext.h"
#include "IRenderer.h"
#include <cstdlib>

void env_steam::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    // Source env_steam spawnflags: 1 = Start On
    m_on = (sf & 1) != 0;
    if (sf == 0) m_on = true;  // 默认开
    // 用 spawnrate 或 默认
    m_steamScale = data.GetFloat("scale", 1.0f);
}

void env_steam::Think(World& world, float dt) {
    Entity::Think(world, dt);
    if (!m_enabled || !m_on) return;
    if (!m_ctx || !m_ctx->renderer) return;

    m_spawnAccum += dt;
    if (m_spawnAccum < 0.05f) return;
    m_spawnAccum = 0.0f;

    float pos[3] = { m_position.x, m_position.y + 4.0f, m_position.z };
    // 用实体朝向上喷（angles 的 pitch/yaw）——简化：向上
    float dir[3] = { 0.0f, 1.0f, 0.0f };
    m_ctx->renderer->SpawnParticleEffect(ParticleEffect::Steam, pos, dir, m_steamScale, 1);
}

void env_steam::AcceptInput(World& world, const std::string& inputName,
                            Entity* activator, const std::string& param) {
    if (inputName == "TurnOn")  { m_on = true;  return; }
    if (inputName == "TurnOff") { m_on = false; return; }
    Entity::AcceptInput(world, inputName, activator, param);
}