// games/hl2/env_fire.h
#pragma once
#include "Entity.h"

class env_fire : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
    bool IsBurning() const { return m_burning; }
private:
    bool m_burning = false;
    float m_fireSize = 32.0f;
    float m_health = 30.0f;
    float m_spawnAccum = 0.0f;   // 新增
};