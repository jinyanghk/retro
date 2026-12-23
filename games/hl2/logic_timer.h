// games/hl2/logic_timer.h
#pragma once
#include "Entity.h"

class logic_timer : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
private:
    float m_refireTime = 1.0f;
    float m_timer = 0.0f;
    bool m_useRandomTime = false;
    float m_minRandom = 0.0f;
    float m_maxRandom = 0.0f;
};