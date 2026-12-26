// games/hl2/env_firesource.h
#pragma once
#include "Entity.h"

class env_firesource : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
private:
    float m_radius = 64.0f;
    float m_damage = 10.0f;
    float m_accum = 0.0f;
};