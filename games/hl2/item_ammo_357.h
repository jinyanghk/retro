// item_ammo_357.h
#pragma once
#include "BasePickup.h"

class item_ammo_357 : public BasePickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
protected:
    bool OnPickup(World& world) override;
private:
    int m_ammoAmount = 6;
};
