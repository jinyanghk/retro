// games/hl2/env_steam.h
#pragma once
#include "Entity.h"

class env_steam : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
    bool IsOn() const { return m_on; }
private:
    bool  m_on = false;
    float m_steamSize = 32.0f;
    float m_steamLength = 64.0f;
    float m_steamSpeed = 100.0f;
};