#include "trigger_multiple.h"
#include "filter_activator_name.h"
#include "filter_activator_class.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include <glm/glm.hpp>
#include <cstdio>

void trigger_multiple::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_waitTime = data.GetFloat("wait", 1.0f);
    int sd = data.GetInt("startdisabled", data.GetInt("StartDisabled", 0));
    m_enabled = (sd == 0);          // 基类成员
    m_playerInside = false;
    m_retriggerCooldown = 0.0f;

    m_filterName = data.GetString("filtername", "");

    // 阶段 3：碰撞体（kinematic sensor）——用 bbox 做 trap body
    float half[3] = {
        (m_bboxMaxs.x - m_bboxMins.x) * 0.5f,
        (m_bboxMaxs.y - m_bboxMins.y) * 0.5f,
        (m_bboxMaxs.z - m_bboxMins.z) * 0.5f
    };
    if (half[0] > 0.1f && half[1] > 0.1f && half[2] > 0.1f) {
        float center[3] = {
            m_position.x + (m_bboxMaxs.x + m_bboxMins.x) * 0.5f,
            m_position.y + (m_bboxMaxs.y + m_bboxMins.y) * 0.5f,
            m_position.z + (m_bboxMaxs.z + m_bboxMins.z) * 0.5f
        };
        uint32_t body = m_ctx->physics->CreateTrapBody(center, half, this);
        if (body != 0) world.RegisterBody(body, this);
    }
}

void trigger_multiple::Think(World& world, float dt) {
    if (!m_enabled) return;
    if (m_retriggerCooldown > 0.0f) m_retriggerCooldown -= dt;

    glm::vec3 worldMin = m_position + m_bboxMins;
    glm::vec3 worldMax = m_position + m_bboxMaxs;

    glm::vec3 playerPos = world.GetPlayerPosition();
    const float pr = 16.0f, ph = 36.0f;
    bool inside =
        playerPos.x + pr >= worldMin.x && playerPos.x - pr <= worldMax.x &&
        playerPos.y + ph >= worldMin.y && playerPos.y - ph <= worldMax.y &&
        playerPos.z + pr >= worldMin.z && playerPos.z - pr <= worldMax.z;

    if (inside && !m_playerInside && m_retriggerCooldown <= 0.0f) {
        FireOutput(world, "OnStartTouch", nullptr);
        FireOutput(world, "OnTrigger", nullptr);
        m_retriggerCooldown = m_waitTime;
    } else if (!inside && m_playerInside) {
        FireOutput(world, "OnEndTouch", nullptr);
    }
    m_playerInside = inside;
}

void trigger_multiple::AcceptInput(World& world, const std::string& inputName,
                                   Entity* activator, const std::string& param) {
    if (inputName == "Trigger") {
        FireOutput(world, "OnTrigger", activator, param);
        return;
    }
    if (inputName == "TouchTest") {
        // 简化：如果玩家当前在 bbox 内，fire OnTouching；否则 OnNotTouching
        glm::vec3 worldMin = m_position + m_bboxMins;
        glm::vec3 worldMax = m_position + m_bboxMaxs;
        glm::vec3 playerPos = world.GetPlayerPosition();
        const float pr = 16.0f, ph = 36.0f;
        bool inside =
            playerPos.x + pr >= worldMin.x && playerPos.x - pr <= worldMax.x &&
            playerPos.y + ph >= worldMin.y && playerPos.y - ph <= worldMax.y &&
            playerPos.z + pr >= worldMin.z && playerPos.z - pr <= worldMax.z;
        FireOutput(world, inside ? "OnTouching" : "OnNotTouching", activator);
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}

bool trigger_multiple::PassesFilter(World& world, Entity* activator) {
    if (m_filterName.empty()) return true;
    auto filters = world.FindEntitiesByName(m_filterName);
    if (filters.empty()) return true;  // filter 不存在则放行
    // 现在只有玩家（activator 为 nullptr）—— 玩家没有 Entity，filter_activator_name 会 match 不到
    // 阶段 3：玩家无 Entity 时，filter 默认放行（或用 !player 特殊判断）
    // 后续玩家实体化后再改
    for (Entity* f : filters) {
        if (auto* fn = dynamic_cast<filter_activator_name*>(f)) {
            if (activator && !fn->PassesFilter(activator)) return false;
        } else if (auto* fc = dynamic_cast<filter_activator_class*>(f)) {
            if (activator && !fc->PassesFilter(activator)) return false;
        }
    }
    return true;
}