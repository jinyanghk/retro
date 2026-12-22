// games/hl2/logic_auto.h
#pragma once
#include "Entity.h"

class logic_auto : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void OnMapSpawn(World& world) override;

private:
    bool m_removeOnFire = false;
    bool m_onlyFireOnce = false;
    bool m_fired = false;
};