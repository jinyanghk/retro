// item_suit.cpp
#include "item_suit.h"
#include "World.h"

void item_suit::Spawn(World& world, const EntitySpawnData& data) {
    m_modelName = "models/items/hevsuit.mdl";
    m_halfExtents = glm::vec3(14.0f, 28.0f, 14.0f);
    BasePickup::Spawn(world, data);
}

bool item_suit::OnPickup(World& world) {
    auto* ps = world.GetPlayerState();
    if (!ps || ps->hasSuit) return false;
    ps->hasSuit = true;
    return true;
}

