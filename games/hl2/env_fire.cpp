// games/hl2/env_fire.cpp
#include "env_fire.h"
#include "World.h"
#include <cstdlib>

void env_fire::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    m_burning = (sf & 1) != 0;       // 1 = Start On
    m_health  = data.GetFloat("health", 30.0f);
    m_fireSize = data.GetFloat("firesize", 32.0f);
}

void env_fire::Think(World& world, float dt) {
    // 阶段 3：无每帧动作；渲染侧读 IsBurning()
}

void env_fire::AcceptInput(World& world, const std::string& inputName,
                           Entity* activator, const std::string& param) {
    if (inputName == "StartFire") {
        if (!m_burning) {
            m_burning = true;
            FireOutput(world, "OnIgnited", activator);
        }
        return;
    }
    if (inputName == "Extinguish") {
        if (m_burning) {
            m_burning = false;
            FireOutput(world, "OnExtinguished", activator);
        }
        return;
    }
    if (inputName == "Toggle") {
        if (m_burning) AcceptInput(world, "Extinguish", activator, param);
        else AcceptInput(world, "StartFire", activator, param);
        return;
    }
    if (inputName == "SetFireSize") {
        m_fireSize = (float)std::atof(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}