// games/hl2/logic_relay.h
#pragma once
#include "Entity.h"

class logic_relay : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

private:
    float m_wait = 0.0f;
    float m_nextTriggerTime = 0.0f;
    bool  m_triggerOnce = false;
    bool  m_triggered = false;
};