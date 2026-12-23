#pragma once

#include "Entity.h"

class npc_enemyfinder : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    int GetRenderEntityType() const override { return -1; }

private:
    float m_minSearchDist = 0.0f;
    float m_maxSearchDist = 1024.0f;
    float m_scanTimer = 0.0f;
    bool  m_seesEnemy = false;
};
