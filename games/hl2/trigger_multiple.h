#pragma once
#include "Entity.h"
#include <string>

class trigger_multiple : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

protected:
    bool  m_playerInside = false;
    float m_waitTime = 1.0f;
    float m_retriggerCooldown = 0.0f;
    std::string m_filterName;
    bool  m_fireOnce = false;      // 新：trigger_once 用

private:
    bool  PassesFilter(World& world, Entity* activator);
};