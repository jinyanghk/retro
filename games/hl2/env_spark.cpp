// games/hl2/env_spark.cpp
#include "env_spark.h"
#include "World.h"
#include "EngineContext.h"
#include "IRenderer.h"
#include "env_fire.h"

void env_spark::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    // Source env_spark spawnflags:
    // 1 = Toggle (start on), 2 = StartOn, 4 = SparkOnce? 不确定
    m_on = (sf & 1) != 0;
    m_continuous = (sf & 2) != 0;
    m_interval = data.GetFloat("delay", 0.5f);
    if (m_interval <= 0.01f) m_interval = 0.5f;
}

void env_spark::Think(World& world, float dt) {
    Entity::Think(world, dt);
    if (!m_enabled || !m_on) return;
    if (!m_ctx || !m_ctx->renderer) return;
    if (!m_continuous && m_spawnAccum > 0.0f) {
        // 非连续：只打一次，然后关
        m_on = false;
        return;
    }

    m_spawnAccum += dt;
    if (m_spawnAccum < m_interval) return;
    m_spawnAccum = 0.0f;

    float pos[3] = { m_position.x, m_position.y + 4.0f, m_position.z };
    float dir[3] = { 0.0f, 1.0f, 0.0f };
    m_ctx->renderer->SpawnParticleEffect(ParticleEffect::Spark, pos, dir, 1.0f, 6);

    if (!m_continuous) m_on = false;
}

void env_spark::AcceptInput(World& world, const std::string& inputName,
                            Entity* activator, const std::string& param) {
    if (inputName == "Spark")     { m_on = true; m_spawnAccum = m_interval; return; }
    if (inputName == "Enable")    { m_on = true; return; }
    if (inputName == "Disable")   { m_on = false; return; }
    if (inputName == "Toggle")    { m_on = !m_on; return; }
    if (inputName == "SparkOnce") {
        if (m_ctx && m_ctx->renderer) {
            float pos[3] = { m_position.x, m_position.y + 4.0f, m_position.z };
            float dir[3] = { 0.0f, 1.0f, 0.0f };
            m_ctx->renderer->SpawnParticleEffect(ParticleEffect::Spark, pos, dir, 1.0f, 6);
        }
        // 火花点燃附近 env_fire（fire_nodes）
        const float r = 128.0f;  // 或 256
        for (const auto& up : world.GetEntities()) {
            if (!up || up->IsPendingKill()) continue;
            if (auto* fire = dynamic_cast<env_fire*>(up.get())) {
                glm::vec3 d = fire->GetPosition() - m_position;
                if (glm::dot(d, d) <= r * r) {
                    fire->AcceptInput(world, "StartFire", activator, "");
                }
            }
        }     
        FireOutput(world, "OnSpark", activator);
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}