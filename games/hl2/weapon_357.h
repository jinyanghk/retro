// weapon_357.h
#pragma once
#include "WeaponPickup.h"

class weapon_357 : public WeaponPickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override {
        ConfigureWeapon("models/weapons/w_357.mdl", 0, 0, 6, 150);
        BasePickup::Spawn(world, data);
    }
};
