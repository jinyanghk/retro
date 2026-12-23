#include "npc_zombie_torso.h"
#include "World.h"
#include "AStar.h"
#include "MapData.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include <cmath>

void npc_zombie_torso::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    if (data.record) m_position = data.record->origin + glm::vec3(0.0f, 12.0f, 0.0f);

    if (m_health <= 0.0f) m_health = 50.0f;
    m_yaw = m_angles.y;

    if (m_ctx && m_ctx->physics) {
        m_charId = m_ctx->physics->CreateCharacter(m_position.x, m_position.y, m_position.z);

        float hbCenter[3] = { m_position.x, m_position.y + 8.0f, m_position.z };
        float hbHalf[3]   = { 15.0f, 14.0f, 15.0f };
        uint32_t hitboxId = m_ctx->physics->CreateTrapBody(hbCenter, hbHalf, this);
        if (hitboxId != 0) world.RegisterBody(hitboxId, this);
    }
}

void npc_zombie_torso::Think(World& world, float dt) {
    if (m_state == AIState::Dead || !m_ctx || !m_ctx->physics) return;

    if (m_attackCooldown > 0.0f) m_attackCooldown -= dt;

    glm::vec3 playerPos = world.GetPlayerPosition();
    glm::vec3 toPlayer = playerPos - m_position;
    toPlayer.y = 0.0f;
    float dist = glm::length(toPlayer);

    glm::vec3 moveVel(0.0f);

    if (dist > m_aggroRange) {
        m_state = AIState::Idle;
    } else if (dist <= m_attackRange) {
        m_state = AIState::Attack;
        if (m_attackCooldown <= 0.0f) {
            m_attackCooldown = 1.4f;
            world.DamagePlayer(m_attackDamage);
        }
    } else {
        m_state = AIState::Chase;
    }

    if (m_state == AIState::Chase) {
        UpdateNavigation(world, playerPos, dt);
        glm::vec3 moveTarget = !m_path.empty() ? m_path.front() : playerPos;
        glm::vec3 dir = moveTarget - m_position;
        dir.y = 0.0f;
        if (glm::length(dir) > 0.1f) {
            dir = glm::normalize(dir);
            m_yaw = glm::degrees(std::atan2(dir.z, dir.x));
            moveVel = glm::vec3(dir.x * m_moveSpeed, 0.0f, dir.z * m_moveSpeed);
        }
    } else if (m_state == AIState::Attack && dist > 0.1f) {
        glm::vec3 dir = glm::normalize(toPlayer);
        m_yaw = glm::degrees(std::atan2(dir.z, dir.x));
    }

    bool grounded = false;
    float newPos[3] = { 0 };
    float velArr[3] = { moveVel.x, moveVel.y, moveVel.z };
    m_ctx->physics->UpdateCharacter(m_charId, velArr, dt, &grounded, newPos);
    m_position = glm::vec3(newPos[0], newPos[1], newPos[2]);

    if (HasBody()) {
        m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y + 8.0f, m_position.z);
    }
}

void npc_zombie_torso::UpdateNavigation(World& world, const glm::vec3& targetPos, float dt) {
    m_repathTimer -= dt;
    if (m_repathTimer <= 0.0f) {
        m_repathTimer = 0.6f;
        const MapData* map = world.GetMapData();
        m_path = map ? FindPath(*map, m_position, targetPos) : std::vector< glm::vec3 >{ targetPos };
    }
    if (!m_path.empty()) {
        glm::vec3 flatDiff = m_path.front() - m_position;
        flatDiff.y = 0.0f;
        if (glm::length(flatDiff) < 28.0f && m_path.size() > 1) {
            m_path.erase(m_path.begin());
        }
    }
}

void npc_zombie_torso::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    (void)force;
    if (m_state == AIState::Dead) return;

    m_health -= amount;
    if (m_health <= 0.0f) {
        m_health = 0.0f;
        m_state = AIState::Dead;
        FireOutput(world, "OnDeath", attacker);
        MarkForKill();
    }
}

void npc_zombie_torso::Destroy(World& world) {
    if (m_charId >= 0 && m_ctx && m_ctx->physics) {
        m_ctx->physics->DestroyCharacter(m_charId);
        m_charId = -1;
    }
    Entity::Destroy(world);
}
