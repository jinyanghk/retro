// weapon_frag.h
#pragma once
#include "WeaponPickup.h"

class weapon_frag : public WeaponPickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override {
        ConfigureWeapon("models/weapons/w_grenade.mdl", 1, 1, 1, 60);
        BasePickup::Spawn(world, data);
    }
};
