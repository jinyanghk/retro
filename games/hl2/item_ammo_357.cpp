// item_ammo_357.cpp
#include "item_ammo_357.h"
#include "World.h"
#include <algorithm>

void item_ammo_357::Spawn(World& world, const EntitySpawnData& data) {
    m_modelName = "models/items/357ammo.gltf";
    m_halfExtents = glm::vec3(6.0f, 5.0f, 6.0f);
    BasePickup::Spawn(world, data);
    m_ammoAmount = data.GetInt("ammo", 6);
}

bool item_ammo_357::OnPickup(World& world) {
    auto* ps = world.GetPlayerState();
    constexpr int kMaxAmmo = 150;
    if (!ps || ps->ammo[0] >= kMaxAmmo) return false;
    ps->ammo[0] = std::min(kMaxAmmo, ps->ammo[0] + m_ammoAmount);
    return true;
}

