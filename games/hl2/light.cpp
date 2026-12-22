// games/hl2/light.cpp
#include "light.h"
#include "World.h"
#include <cstdlib>

void light::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    m_on = (sf & 1) == 0;   // 1 = Start off
    m_intensity = 1.0f;
}

void light::AcceptInput(World& world, const std::string& inputName,
                        Entity* activator, const std::string& param) {
    if (inputName == "TurnOn")  { m_on = true;  m_intensity = 1.0f; return; }
    if (inputName == "TurnOff") { m_on = false; m_intensity = 0.0f; return; }
    if (inputName == "Toggle")  { m_on = !m_on; m_intensity = m_on ? 1.0f : 0.0f; return; }
    if (inputName == "SetBrightness") {
        // param 可能是 "1" 或 "1 2 3" 颜色+亮度，先取第一个 float
        m_intensity = std::atof(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}