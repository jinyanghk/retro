#pragma once
#include "Entity.h"

class trigger_multiple : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

private:
    bool  m_playerInside = false;
    bool  m_enabled = true;
    float m_waitTime = 1.0f;
    float m_retriggerCooldown = 0.0f;
};