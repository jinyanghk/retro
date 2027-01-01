#include "npc_zombie.h"
#include "EntityFactory.h"
#include "World.h"
#include "AStar.h"
#include "MapData.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include "IAudio.h"
#include <cmath>
#include <algorithm>

void npc_zombie::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    // m_position 统一为“胶囊体中心”。胶囊半高 17（CapsuleShapeSettings(17, 14)），
    // 旧代码的 +36 是 Hitbox 半高，CharacterVirtual 之后不再适用。
    if (data.record) m_position = data.record->origin + glm::vec3(0.0f, 17.0f, 0.0f);

    if (m_health <= 0.0f) m_health = 100.0f;
    m_yaw = m_angles.y;

    // 1. 创建虚体角色（负责移动和寻路）
    m_charId = m_ctx->physics->CreateCharacter(m_position.x, m_position.y, m_position.z);
    
    // 2. 创建 Hitbox（负责吃子弹，不挡路）
    float hbCenter[3] = { m_position.x, m_position.y + 19.0f, m_position.z };
    float hbHalf[3] = { 16.0f, 36.0f, 16.0f };
    uint32_t hitboxId = m_ctx->physics->CreateTrapBody(hbCenter, hbHalf, this);
    world.RegisterBody(hitboxId, this);
}

void npc_zombie::Think(World& world, float dt) {
    if (m_state == AIState::Dead) return;

    if (m_attackCooldown > 0.0f) m_attackCooldown -= dt;

    glm::vec3 playerPos = world.GetPlayerPosition();
    glm::vec3 toPlayer = playerPos - m_position;
    toPlayer.y = 0.0f;
    float dist = glm::length(toPlayer);

    glm::vec3 moveVel(0.0f);

    // ==========================================
    // 1. 状态切换
    // ==========================================
    // Spawn 后（或 Think 首次进入 Chase）
    // 状态切换
    if (dist > m_aggroRange) {
        if (m_state != AIState::Idle) { /* 可选: Zombie.Idle */ }
        m_state = AIState::Idle;
    } else if (dist <= m_attackRange) {
        if (m_state != AIState::Attack) {
            // 首次进 Attack，播攻击语音
            if (m_ctx && m_ctx->audio)
                m_ctx->audio->PlaySfxByPath("Zombie.Attack", &m_position.x, 1.0f, false);
        }
        m_state = AIState::Attack;
        if (m_attackCooldown <= 0.0f) {
            m_attackCooldown = 1.2f;
            world.DamagePlayer(m_attackDamage);
            if (m_ctx && m_ctx->audio)
                m_ctx->audio->PlaySfxByPath("Zombie.AttackHit", &m_position.x, 1.0f, false);
        }
    } else {
        if (m_state != AIState::Chase) {
            // 首次进 Chase，Alert
            if (m_ctx && m_ctx->audio)
                m_ctx->audio->PlaySfxByPath("Zombie.Alert", &m_position.x, 1.0f, false);
        }
        m_state = AIState::Chase;
    }

    // ==========================================
    // 2. 动作执行
    // ==========================================
    if (m_state == AIState::Chase) {
        UpdateNavigation(world, playerPos, dt);

        glm::vec3 moveTarget = !m_path.empty() ? m_path.front() : playerPos;
        glm::vec3 dir = moveTarget - m_position;
        dir.y = 0.0f;
        float len = glm::length(dir);
        
        if (len > 0.1f) {
            dir = glm::normalize(dir);
            m_yaw = glm::degrees(std::atan2(dir.z, dir.x));
            moveVel = glm::vec3(dir.x * m_moveSpeed, 0.0f, dir.z * m_moveSpeed);
        }
    } else if (m_state == AIState::Attack) {
        if (dist > 0.1f) {
            glm::vec3 dirToPlayer = glm::normalize(toPlayer);
            m_yaw = glm::degrees(std::atan2(dirToPlayer.z, dirToPlayer.x));
        }
    }

    // ==========================================
    // 3. 物理移动
    // ==========================================
    bool grounded = false;
    float newPos[3] = {0};
    float velArr[3] = { moveVel.x, moveVel.y, moveVel.z };
    
    m_ctx->physics->UpdateCharacter(m_charId, velArr, dt, &grounded, newPos);
    
    m_position = glm::vec3(newPos[0], newPos[1], newPos[2]);

    // 同步 Hitbox 到丧尸的新位置
    if (HasBody()) {
        m_ctx->physics->SetBodyPosition(m_bodyId,
            m_position.x, m_position.y + 19.0f, m_position.z);
    }    
}

void npc_zombie::UpdateNavigation(World& world, const glm::vec3& targetPos, float dt) {
    m_repathTimer -= dt;
    if (m_repathTimer <= 0.0f) {
        m_repathTimer = 0.5f;
        const MapData* map = world.GetMapData();
        if (map) {
            m_path = FindPath(*map, m_position, targetPos);
        } else {
            m_path = { targetPos };
        }
    }

    if (!m_path.empty()) {
        glm::vec3 flatDiff = m_path.front() - m_position;
        flatDiff.y = 0.0f;
        if (glm::length(flatDiff) < 28.0f && m_path.size() > 1) {
            m_path.erase(m_path.begin());
        }
    }
}

void npc_zombie::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    if (m_state == AIState::Dead) return;

    m_health -= amount;
    if (m_ctx && m_ctx->audio)
        m_ctx->audio->PlaySfxByPath("Zombie.Pain", &m_position.x, 1.0f, false);    
    if (m_health <= 0.0f) {
        m_health = 0.0f;
        m_state = AIState::Dead;
        if (m_ctx && m_ctx->audio)
            m_ctx->audio->PlaySfxByPath("Zombie.Die", &m_position.x, 1.0f, false);        
        FireOutput(world, "OnDeath", attacker);
        MarkForKill();
    }
}

void npc_zombie::Destroy(World& world) {
    if (m_charId >= 0) {
        m_ctx->physics->DestroyCharacter(m_charId);
        m_charId = -1;
    }
    Entity::Destroy(world);
}