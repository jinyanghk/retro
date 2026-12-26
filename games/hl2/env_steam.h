// games/hl2/env_steam.h
#pragma once
#include "Entity.h"

class env_steam : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
private:
    bool m_on = true;
    float m_spawnAccum = 0.0f;
    float m_steamScale = 1.0f;
};