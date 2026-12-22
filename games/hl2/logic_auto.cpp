// games/hl2/logic_auto.cpp
#include "logic_auto.h"
#include "World.h"

void logic_auto::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    m_removeOnFire = (sf & 1) != 0;   // 1 = Remove on fire
    m_onlyFireOnce = (sf & 2) != 0;   // 2 = Only fire once
}

void logic_auto::OnMapSpawn(World& world) {
    if (m_onlyFireOnce && m_fired) return;
    m_fired = true;
    FireOutput(world, "OnMapSpawn", nullptr, "");
    if (m_removeOnFire) MarkForKill();
}