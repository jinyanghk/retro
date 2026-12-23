// item_healthkit.h
#pragma once
#include "BasePickup.h"

class item_healthkit : public BasePickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
protected:
    bool OnPickup(World& world) override;
private:
    int m_healAmount = 25;
};
