#pragma once
#include "Entity.h"

class math_counter : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    float GetValue() const { return m_value; }
    float GetMin()   const { return m_min; }
    float GetMax()   const { return m_max; }

private:
    float m_value = 0.0f;
    float m_min   = 0.0f;
    float m_max   = 0.0f;
    bool  m_hitMinFired = false;
    bool  m_hitMaxFired = false;
};