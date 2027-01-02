#pragma once
#include "Entity.h"

class env_microphone : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
private:
    bool  m_enabled = false;
    bool  m_fired = false;
    float m_radius = 512.0f;
    float m_cooldown = 0.0f;
    float m_delay = 0.3f;      // “听到”延迟
};