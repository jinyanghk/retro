#include "npc_crow.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include <cctype>
#include <cmath>
#include <glm/glm.hpp>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast< unsigned char >(a[i])) !=
            std::tolower(static_cast< unsigned char >(b[i]))) {
            return false;
        }
    }
    return true;
}
} // namespace

void npc_crow::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    if (m_health <= 0.0f) m_health = 5.0f;
    m_flying = false;

    if (m_ctx && m_ctx->physics) {
        float center[3] = { m_position.x, m_position.y + 6.0f, m_position.z };
        float half[3]   = { 6.0f, 6.0f, 6.0f };
        uint32_t body = m_ctx->physics->CreateTrapBody(center, half, this);
        if (body != 0) world.RegisterBody(body, this);
    }
}

void npc_crow::StartFlying() {
    if (m_flying) return;
    m_flying = true;
    m_flyTimer = 4.0f;
    float yawRad = glm::radians(m_angles.y);
    m_flyVel = glm::vec3(std::cos(yawRad) * 180.0f, 220.0f, std::sin(yawRad) * 180.0f);
}

void npc_crow::Think(World& world, float dt) {
    if (IsPendingKill()) return;

    if (!m_flying) {
        float dist = glm::length(world.GetPlayerPosition() - m_position);
        if (dist < 220.0f) {
            StartFlying();
        }
    } else {
        m_position += m_flyVel * dt;
        if (HasBody() && m_ctx && m_ctx->physics) {
            m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y + 6.0f, m_position.z);
        }
        m_flyTimer -= dt;
        if (m_flyTimer <= 0.0f) {
            MarkForKill();
        }
    }
}

void npc_crow::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    (void)force;
    if (IsPendingKill()) return;
    m_health -= amount;
    if (m_health <= 0.0f) {
        m_health = 0.0f;
        FireOutput(world, "OnDeath", attacker);
        MarkForKill();
    } else {
        StartFlying();
    }
}

void npc_crow::AcceptInput(World& world, const std::string& inputName,
                           Entity* activator, const std::string& param) {
    if (IEquals(inputName, "FlyAway")) {
        StartFlying();
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
