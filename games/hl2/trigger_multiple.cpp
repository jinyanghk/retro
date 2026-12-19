#include "trigger_multiple.h"
#include "World.h"
#include "EngineContext.h"
#include <glm/glm.hpp>

void trigger_multiple::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_waitTime = data.GetFloat("wait", 1.0f);
    int sd = data.GetInt("startdisabled", data.GetInt("StartDisabled", 0));
    m_enabled  = (sd == 0);
    m_playerInside = false;
    m_retriggerCooldown = 0.0f;
}

void trigger_multiple::Think(World& world, float dt) {
    if (!m_enabled) return;
    if (m_retriggerCooldown > 0.0f) m_retriggerCooldown -= dt;

    // bbox 是相对 origin 的偏移（MapIO 导出 bbox_mins = m_vecBBoxMins - m_vecPos）
    glm::vec3 worldMin = m_position + m_bboxMins;
    glm::vec3 worldMax = m_position + m_bboxMaxs;

    // 玩家胶囊近似：半径 16，半高 36（PlayerState 默认值）
    glm::vec3 playerPos = world.GetPlayerPosition();
    const float pr = 16.0f, ph = 36.0f;
    bool inside =
        playerPos.x + pr >= worldMin.x && playerPos.x - pr <= worldMax.x &&
        playerPos.y + ph >= worldMin.y && playerPos.y - ph <= worldMax.y &&
        playerPos.z + pr >= worldMin.z && playerPos.z - pr <= worldMax.z;

    if (inside && !m_playerInside && m_retriggerCooldown <= 0.0f) {
        FireOutput(world, "OnTrigger", nullptr);
        m_retriggerCooldown = m_waitTime;
    }
    m_playerInside = inside;
}

void trigger_multiple::AcceptInput(World& world, const std::string& inputName,
                                   Entity* activator, const std::string& param) {
    if (inputName == "Enable")       m_enabled = true;
    else if (inputName == "Disable") m_enabled = false;
    else if (inputName == "Toggle")  m_enabled = !m_enabled;
    else if (inputName == "Trigger") FireOutput(world, "OnTrigger", activator);
    else Entity::AcceptInput(world, inputName, activator, param);
}