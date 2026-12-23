// item_battery.h
#pragma once
#include "BasePickup.h"

class item_battery : public BasePickup {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
protected:
    bool OnPickup(World& world) override;
private:
    int m_armorAmount = 15;
};
