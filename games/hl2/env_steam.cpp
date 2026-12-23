// games/hl2/env_steam.cpp
#include "env_steam.h"
#include "World.h"
#include <cstdlib>

void env_steam::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    m_on = (sf & 1) != 0;   // 1 = Start On
    m_steamSize   = data.GetFloat("steamsize", 32.0f);
    m_steamLength = data.GetFloat("steamlength", 64.0f);
    m_steamSpeed  = data.GetFloat("steamspeed", 100.0f);
}

void env_steam::Think(World& world, float dt) {
    // 阶段 3：无每帧动作；渲染侧阶段 6 读 IsOn()
}

void env_steam::AcceptInput(World& world, const std::string& inputName,
                            Entity* activator, const std::string& param) {
    if (inputName == "TurnOn")  { 
        printf("[env_steam] TurnOn\n");
        m_on = true;  return; 
    }
    if (inputName == "TurnOff") { m_on = false; return; }
    if (inputName == "Toggle")  { m_on = !m_on; return; }
    if (inputName == "SetSteamSize") {
        m_steamSize = (float)std::atof(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}