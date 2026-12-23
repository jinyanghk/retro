// weapon_crowbar.h
#pragma once
#include "WeaponPickup.h"

class weapon_crowbar : public WeaponPickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override {
        ConfigureWeapon("models/weapons/w_crowbar.mdl", 0, -1, 0, 0);
        BasePickup::Spawn(world, data);
    }
};
