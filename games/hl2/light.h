// games/hl2/light.h
#pragma once
#include "Entity.h"

class light : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
    float GetIntensity() const { return m_intensity; }
private:
    float m_intensity = 1.0f;
    bool  m_on = true;
};