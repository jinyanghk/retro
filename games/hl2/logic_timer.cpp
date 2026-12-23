// games/hl2/logic_timer.cpp
#include "logic_timer.h"
#include "World.h"
#include <cstdlib>

void logic_timer::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_refireTime = data.GetFloat("RefireTime", data.GetFloat("refiretime", 1.0f));
    m_useRandomTime = data.GetInt("UseRandomTime", data.GetInt("userandomtime", 0)) != 0;
    m_minRandom = data.GetFloat("LowerRandomBound", data.GetFloat("lowerrandombound", 0.0f));
    m_maxRandom = data.GetFloat("UpperRandomBound", data.GetFloat("upperrandombound", 0.0f));
    m_timer = m_refireTime;
    int sd = data.GetInt("StartDisabled", data.GetInt("startdisabled", 0));
    m_enabled = (sd == 0);
}

void logic_timer::Think(World& world, float dt) {
    if (!m_enabled) return;
    m_timer -= dt;
    if (m_timer <= 0.0f) {
        FireOutput(world, "OnTimer", nullptr);
        if (m_useRandomTime && m_maxRandom > m_minRandom) {
            float r = (float)std::rand() / RAND_MAX;
            m_timer = m_minRandom + r * (m_maxRandom - m_minRandom);
        } else {
            m_timer = m_refireTime;
        }
    }
}

void logic_timer::AcceptInput(World& world, const std::string& inputName,
                              Entity* activator, const std::string& param) {
    if (inputName == "RefireTime") {
        m_refireTime = (float)std::atof(param.c_str());
        return;
    }
    if (inputName == "ResetTimer") {
        m_timer = m_refireTime;
        return;
    }
    if (inputName == "Enable")  { m_enabled = true;  return; }
    if (inputName == "Disable") { m_enabled = false; return; }
    if (inputName == "Toggle")  { m_enabled = !m_enabled; return; }
    Entity::AcceptInput(world, inputName, activator, param);
}