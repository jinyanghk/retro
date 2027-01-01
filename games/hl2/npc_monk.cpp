#include "npc_monk.h"
#include "World.h"
#include "AStar.h"
#include "MapData.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include "logic_choreographed_scene.h"
#include <cmath>

void npc_monk::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    if (data.record) m_position = data.record->origin + glm::vec3(0.0f, 36.0f, 0.0f);

    if (m_health <= 0.0f) m_health = 100.0f;
    m_yaw = m_angles.y;

    if (m_ctx && m_ctx->physics) {
        m_charId = m_ctx->physics->CreateCharacter(m_position.x, m_position.y, m_position.z);

        float hbCenter[3] = { m_position.x, m_position.y, m_position.z };
        float hbHalf[3]   = { 16.0f, 36.0f, 16.0f };
        uint32_t hitboxId = m_ctx->physics->CreateTrapBody(hbCenter, hbHalf, this);
        if (hitboxId != 0) world.RegisterBody(hitboxId, this);
    }
}

void npc_monk::SetScriptedGoal(const glm::vec3& goal, Entity* scheduleOwner) {
    m_goalPos = goal;
    m_hasGoal = true;
    m_repathTimer = 0.0f;
    m_scheduleOwnerId = scheduleOwner ? scheduleOwner->GetId() : 0;
}

void npc_monk::ClearScriptedGoal() {
    m_hasGoal = false;
    m_path.clear();
    m_scheduleOwnerId = 0;
}

void npc_monk::Think(World& world, float dt) {
    if (IsPendingKill() || !m_ctx || !m_ctx->physics) return;

    if (m_gestureTimer > 0.0f) {
        m_gestureTimer -= dt;
        // gesture 期间不覆盖 animName
    } else {
        if (m_hasGoal) m_animName = "walk";
        else m_animName = "idle";
    }

    glm::vec3 moveVel(0.0f);

    if (m_hasGoal) {
        glm::vec3 flatGoal = m_goalPos - m_position;
        flatGoal.y = 0.0f;
        if (glm::length(flatGoal) <= 32.0f) {
            uint32_t schedId = m_scheduleOwnerId;
            ClearScriptedGoal();
            if (schedId != 0) {
                if (Entity* sched = world.GetEntityById(schedId)) {
                    sched->FireOutput(world, "OnScheduleComplete", this);
                }
            }
        } else {
            m_repathTimer -= dt;
            if (m_repathTimer <= 0.0f) {
                m_repathTimer = 0.5f;
                const MapData* map = world.GetMapData();
                m_path = map ? FindPath(*map, m_position, m_goalPos) : std::vector< glm::vec3 >{ m_goalPos };
            }
            if (!m_path.empty()) {
                glm::vec3 flatDiff = m_path.front() - m_position;
                flatDiff.y = 0.0f;
                if (glm::length(flatDiff) < 28.0f && m_path.size() > 1) {
                    m_path.erase(m_path.begin());
                }
            }

            glm::vec3 moveTarget = !m_path.empty() ? m_path.front() : m_goalPos;
            glm::vec3 dir = moveTarget - m_position;
            dir.y = 0.0f;
            if (glm::length(dir) > 0.1f) {
                dir = glm::normalize(dir);
                m_yaw = glm::degrees(std::atan2(dir.z, dir.x));
                moveVel = glm::vec3(dir.x * m_moveSpeed, 0.0f, dir.z * m_moveSpeed);
            }
        }
    }

    bool grounded = false;
    float newPos[3] = { 0 };
    float velArr[3] = { moveVel.x, moveVel.y, moveVel.z };
    m_ctx->physics->UpdateCharacter(m_charId, velArr, dt, &grounded, newPos);
    m_position = glm::vec3(newPos[0], newPos[1], newPos[2]);

    if (HasBody()) {
        m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y, m_position.z);
    }
}

void npc_monk::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    (void)force;
    if (IsPendingKill()) return;
    m_health -= amount;
    if (m_health <= 0.0f) {
        m_health = 0.0f;
        FireOutput(world, "OnDeath", attacker);
        MarkForKill();
    }
}

void npc_monk::Destroy(World& world) {
    if (m_charId >= 0 && m_ctx && m_ctx->physics) {
        m_ctx->physics->DestroyCharacter(m_charId);
        m_charId = -1;
    }
    Entity::Destroy(world);
}

void npc_monk::AcceptInput(World& world, const std::string& inputName,
                           Entity* activator, const std::string& param) {
    if (inputName == "StartScripting") {
        // 找 target1 == 自己 targetname 的 logic_choreographed_scene
        auto scenes = world.FindEntitiesByClass("logic_choreographed_scene");
        for (Entity* s : scenes) {
            if (!s || s->IsPendingKill()) continue;
            auto* scene = dynamic_cast<logic_choreographed_scene*>(s);
            if (!scene) continue;
            if (scene->GetTarget1() == GetTargetname()) {   // IEquals 更好
                scene->AcceptInput(world, "Start", this, param);
                break;
            }
        }
        return;
    }
    if (inputName == "StopScripting") {
        auto scenes = world.FindEntitiesByClass("logic_choreographed_scene");
        for (Entity* s : scenes) {
            auto* scene = dynamic_cast<logic_choreographed_scene*>(s);
            if (scene && scene->GetTarget1() == GetTargetname()) {
                scene->AcceptInput(world, "Stop", this, param);
            }
        }
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}