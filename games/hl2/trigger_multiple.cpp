#include "trigger_multiple.h"
#include "filter_activator_name.h"
#include "filter_activator_class.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include <glm/glm.hpp>
#include <cctype>
#include <cstdio>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}
} // namespace

void trigger_multiple::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_waitTime = data.GetFloat("wait", 1.0f);
    int sd = data.GetInt("startdisabled", data.GetInt("StartDisabled", 0));
    m_enabled = (sd == 0);
    m_playerInside = false;
    m_retriggerCooldown = 0.0f;

    m_filterName = data.GetString("filtername", "");

    float half[3] = {
        (m_bboxMaxs.x - m_bboxMins.x) * 0.5f,
        (m_bboxMaxs.y - m_bboxMins.y) * 0.5f,
        (m_bboxMaxs.z - m_bboxMins.z) * 0.5f
    };
    if (m_ctx && m_ctx->physics && half[0] > 0.1f && half[1] > 0.1f && half[2] > 0.1f) {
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

    Entity* activator = world.GetPlayerEntity();

    if (inside && !m_playerInside && m_retriggerCooldown <= 0.0f) {
        if (!PassesFilter(world, activator)) {
            m_playerInside = inside;
            return;
        }
        FireOutput(world, "OnStartTouch", activator);
        FireOutput(world, "OnTrigger", activator);
        m_retriggerCooldown = m_waitTime;

        if (m_fireOnce) {
            m_enabled = false;
            MarkForKill();
        }
    } else if (!inside && m_playerInside) {
        if (PassesFilter(world, activator)) {
            FireOutput(world, "OnEndTouch", activator);
        }
    }
    m_playerInside = inside;
}

void trigger_multiple::AcceptInput(World& world, const std::string& inputName,
                                   Entity* activator, const std::string& param) {
    if (IEquals(inputName, "Trigger")) {
        if (!m_enabled) return;
        if (!PassesFilter(world, activator)) return;
        FireOutput(world, "OnTrigger", activator, param);
        if (m_fireOnce) {
            m_enabled = false;
            //MarkForKill();
        }
        return;
    }
    if (IEquals(inputName, "TouchTest")) {
        glm::vec3 worldMin = m_position + m_bboxMins;
        glm::vec3 worldMax = m_position + m_bboxMaxs;
        glm::vec3 playerPos = world.GetPlayerPosition();
        const float pr = 16.0f, ph = 36.0f;
        Entity* playerEnt = world.GetPlayerEntity();
        bool inside =
            playerPos.x + pr >= worldMin.x && playerPos.x - pr <= worldMax.x &&
            playerPos.y + ph >= worldMin.y && playerPos.y - ph <= worldMax.y &&
            playerPos.z + pr >= worldMin.z && playerPos.z - pr <= worldMax.z &&
            PassesFilter(world, playerEnt);
        FireOutput(world, inside ? "OnTouching" : "OnNotTouching", inside ? playerEnt : activator);
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}

bool trigger_multiple::PassesFilter(World& world, Entity* activator) {
    if (m_filterName.empty()) return true;
    auto filters = world.FindEntitiesByName(m_filterName);
    if (filters.empty()) return true;

    for (Entity* f : filters) {
        if (auto* fn = dynamic_cast<filter_activator_name*>(f)) {
            if (!fn->PassesFilter(activator)) return false;
        } else if (auto* fc = dynamic_cast<filter_activator_class*>(f)) {
            if (!fc->PassesFilter(activator)) return false;
        }
    }
    return true;
}
