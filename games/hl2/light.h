// games/hl2/light.h
#pragma once
#include "Entity.h"
#include <glm/glm.hpp>

class light : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    float GetIntensity() const { return m_intensity; }
    bool  IsOn() const { return m_on; }
    const glm::vec3& GetLightColor() const { return m_color; }
    float GetRadius() const { return m_radius; }
    float GetBrightness() const { return m_brightness; }

    // 动态光查询（供 World::CollectAndSubmitLights 调用）
    bool IsDynamicLight(float outPos[3], float outColor[3],
                        float& outRadius, float& outIntensity) const override;

private:
    float m_intensity = 1.0f;
    bool  m_on = true;
    glm::vec3 m_color{1.0f, 0.95f, 0.85f};
    float m_radius = 200.0f;
    float m_brightness = 1.0f;
};