// item_healthkit.cpp
#include "item_healthkit.h"
#include "World.h"
#include <algorithm>

void item_healthkit::Spawn(World& world, const EntitySpawnData& data) {
    m_modelName = "models/items/healthkit.gltf";
    m_halfExtents = glm::vec3(8.0f, 6.0f, 8.0f);
    BasePickup::Spawn(world, data);
    m_healAmount = data.GetInt("heal", 25);
}

bool item_healthkit::OnPickup(World& world) {
    PlayerState* ps = world.GetPlayerState();
    if (!ps || ps->health >= 100.0f) return false;
    ps->health = std::min(100.0f, ps->health + static_cast< float >(m_healAmount));
    return true;
}
