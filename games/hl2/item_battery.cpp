// item_battery.cpp
#include "item_battery.h"
#include "World.h"
#include <algorithm>

void item_battery::Spawn(World& world, const EntitySpawnData& data) {
    m_modelName = "models/items/battery.gltf";
    m_halfExtents = glm::vec3(6.0f, 8.0f, 6.0f);
    BasePickup::Spawn(world, data);
    m_armorAmount = data.GetInt("armor", 15);
}

bool item_battery::OnPickup(World& world) {
    PlayerState* ps = world.GetPlayerState();
    if (!ps || !ps->hasSuit || ps->armor >= 100.0f) return false;
    ps->armor = std::min(100.0f, ps->armor + static_cast< float >(m_armorAmount));
    return true;
}
