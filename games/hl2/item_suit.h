// item_suit.h
#pragma once
#include "BasePickup.h"

class item_suit : public BasePickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
protected:
    bool OnPickup(World& world) override;
};
