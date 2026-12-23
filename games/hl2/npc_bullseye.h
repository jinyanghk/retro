#pragma once

#include "Entity.h"

class npc_bullseye : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;

    int GetRenderEntityType() const override { return -1; } // Invisible in game

private:
    float m_maxHealth = 35.0f;
    bool  m_halfHealthFired = false;
    bool  m_takeNoDamage = false;
};
