#include "npc_enemyfinder.h"
#include "World.h"
#include <cctype>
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

void npc_enemyfinder::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    m_minSearchDist = data.GetFloat("MinSearchDist", data.GetFloat("minsearchdist", 0.0f));
    m_maxSearchDist = data.GetFloat("MaxSearchDist", data.GetFloat("maxsearchdist", 1024.0f));
    if (m_maxSearchDist <= 0.0f) m_maxSearchDist = 1024.0f;

    int startOn = data.GetInt("StartOn", data.GetInt("starton", 1));
    m_enabled = (startOn != 0);
    m_seesEnemy = false;
}

void npc_enemyfinder::Think(World& world, float dt) {
    if (!m_enabled) return;

    m_scanTimer -= dt;
    if (m_scanTimer > 0.0f) return;
    m_scanTimer = 0.2f;

    glm::vec3 playerPos = world.GetPlayerPosition();
    float dist = glm::length(playerPos - m_position);
    bool inRange = (dist >= m_minSearchDist && dist <= m_maxSearchDist);

    Entity* playerEnt = world.GetPlayerEntity();
    if (inRange && !m_seesEnemy) {
        m_seesEnemy = true;
        FireOutput(world, "OnSeeEnemy", playerEnt);
    } else if (!inRange && m_seesEnemy) {
        m_seesEnemy = false;
        FireOutput(world, "OnLostEnemy", playerEnt);
    }
}

void npc_enemyfinder::AcceptInput(World& world, const std::string& inputName,
                                  Entity* activator, const std::string& param) {
    if (IEquals(inputName, "TurnOn")) {
        m_enabled = true;
        return;
    }
    if (IEquals(inputName, "TurnOff")) {
        if (m_seesEnemy) {
            m_seesEnemy = false;
            FireOutput(world, "OnLostEnemy", world.GetPlayerEntity());
        }
        m_enabled = false;
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
