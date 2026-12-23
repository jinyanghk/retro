// item_ammo_smg1_grenade.cpp
#include "item_ammo_smg1_grenade.h"
#include "World.h"
#include <algorithm>

void item_ammo_smg1_grenade::Spawn(World& world, const EntitySpawnData& data) {
    m_modelName = "models/items/ar2_grenade.gltf";
    m_halfExtents = glm::vec3(4.0f, 6.0f, 4.0f);
    BasePickup::Spawn(world, data);
    m_ammoAmount = data.GetInt("ammo", 1);
}

bool item_ammo_smg1_grenade::OnPickup(World& world) {
    auto* ps = world.GetPlayerState();
    constexpr int kMaxShells = 60;
    if (!ps || ps->ammo[1] >= kMaxShells) return false;
    ps->ammo[1] = std::min(kMaxShells, ps->ammo[1] + m_ammoAmount);
    return true;
}

