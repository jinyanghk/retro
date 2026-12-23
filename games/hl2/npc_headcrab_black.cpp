// npc_headcrab_black.cpp
#include "npc_headcrab_black.h"

void npc_headcrab_black::Spawn(World& world, const EntitySpawnData& data) {
    m_modelPath = "models/headcrabblack.gltf";
    if (m_health <= 0.0f) m_health = 35.0f;
    m_attackDamage = 25.0f;
    m_moveSpeed = 130.0f;
    npc_headcrab::Spawn(world, data);
}
