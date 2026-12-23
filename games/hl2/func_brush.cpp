// games/hl2/func_brush.cpp
#include "func_brush.h"
#include "World.h"

void func_brush::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sd = data.GetInt("StartDisabled", data.GetInt("startdisabled", 0));
    m_enabled = (sd == 0);
}

void func_brush::AcceptInput(World& world, const std::string& inputName,
                             Entity* activator, const std::string& param) {
    // Enable/Disable/Toggle 走基类（m_enabled 变）；渲染/碰撞切换阶段 6
    Entity::AcceptInput(world, inputName, activator, param);
}