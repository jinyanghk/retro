#pragma once
#include "Entity.h"
#include <glm/glm.hpp>

class point_spotlight : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    bool IsLightOn() const { return m_lightOn; }
    const glm::vec3& GetLightColor() const { return m_color; }
    float GetBrightness() const { return m_brightness; }
    float GetSpotLength() const { return m_spotLength; }

private:
    bool      m_lightOn = true;
    glm::vec3 m_color{1.0f, 1.0f, 1.0f};
    float     m_brightness = 1.0f;
    float     m_spotLength = 256.0f;
    float     m_spotWidth = 32.0f;
};