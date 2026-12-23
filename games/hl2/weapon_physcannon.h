// weapon_physcannon.h
#pragma once
#include "WeaponPickup.h"

class weapon_physcannon : public WeaponPickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override {
        ConfigureWeapon("models/weapons/w_physics.gltf", 2, -1, 0, 0);
        BasePickup::Spawn(world, data);
    }
};
