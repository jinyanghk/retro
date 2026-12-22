// games/hl2/env_spark.cpp
#include "env_spark.h"
#include "World.h"
#include <cstdlib>

void env_spark::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_enabled = true;
    m_sparkCount = data.GetFloat("MaxDelay", 8.0f);
}

void env_spark::AcceptInput(World& world, const std::string& inputName,
                            Entity* activator, const std::string& param) {
    if (inputName == "Spark") {
        // 渲染侧阶段 6：调 renderer->SpawnSpark(m_position, count)
        // 现在只 FireOutput OnSpark
        FireOutput(world, "OnSpark", activator);
        return;
    }
    if (inputName == "StartSpark") { m_enabled = true;  return; }
    if (inputName == "StopSpark")  { m_enabled = false; return; }
    if (inputName == "Toggle")     { m_enabled = !m_enabled; return; }
    Entity::AcceptInput(world, inputName, activator, param);
}