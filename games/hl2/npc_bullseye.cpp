#include "npc_bullseye.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"

void npc_bullseye::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    m_health = data.GetFloat("health", 35.0f);
    if (m_health <= 0.0f) m_health = 35.0f;
    m_maxHealth = m_health;
    m_halfHealthFired = false;

    int spawnflags = data.GetInt("spawnflags", 0);
    m_takeNoDamage = (spawnflags & 1) != 0; // SF_BULLSEYE_NONDAMAGE

    float half[3] = { 12.0f, 12.0f, 12.0f };
    if (m_bboxMaxs.x > m_bboxMins.x && m_bboxMaxs.y > m_bboxMins.y && m_bboxMaxs.z > m_bboxMins.z) {
        half[0] = (m_bboxMaxs.x - m_bboxMins.x) * 0.5f;
        half[1] = (m_bboxMaxs.y - m_bboxMins.y) * 0.5f;
        half[2] = (m_bboxMaxs.z - m_bboxMins.z) * 0.5f;
    }

    if (m_ctx && m_ctx->physics) {
        float center[3] = { m_position.x, m_position.y, m_position.z };
        uint32_t body = m_ctx->physics->CreateTrapBody(center, half, this);
        if (body != 0) world.RegisterBody(body, this);
    }
}

void npc_bullseye::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    (void)force;
    if (IsPendingKill() || m_takeNoDamage) return;

    FireOutput(world, "OnTakeDamage", attacker);
    m_health -= amount;

    if (!m_halfHealthFired && m_health <= m_maxHealth * 0.5f) {
        m_halfHealthFired = true;
        FireOutput(world, "OnHalfHealth", attacker);
    }

    if (m_health <= 0.0f) {
        m_health = 0.0f;
        FireOutput(world, "OnDeath", attacker);
        MarkForKill();
    }
}
