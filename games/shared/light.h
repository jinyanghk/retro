#pragma once
#include "Entity.h"
#include <glm/glm.hpp>
#include <string>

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

    bool IsDynamicLight(float outPos[3], float outColor[3],
                        float& outRadius, float& outIntensity) const override;

protected:
    float m_intensity = 1.0f;
    bool  m_on = true;
    glm::vec3 m_color{1.0f, 0.95f, 0.85f};
    float m_radius = 200.0f;
    float m_brightness = 1.0f;
};

class light_spot : public light {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void OnMapSpawn(World& world) override;

    bool IsDynamicLightSpot(float outPos[3], float outColor[3],
                            float& outRadius, float& outIntensity,
                            float outDir[3], float& outInnerCos,
                            float& outOuterCos) const override;

private:
    glm::vec3   m_dir{0.0f, -1.0f, 0.0f};
    float       m_innerCos = 0.866f;
    float       m_outerCos = 0.707f;
    std::string m_target;
};

class light_environment : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;

    bool GetGlobalLight(glm::vec3& outSunDir, glm::vec3& outSunColor, glm::vec3& outAmbient) const;

    // 静态解析：ClientGame 从 mapData entities 的 properties 直接解析
    static bool ParseGlobalLight(const nlohmann::json& properties,
                                 glm::vec3& outSunDir,
                                 glm::vec3& outSunColor,
                                 glm::vec3& outAmbient);

private:
    glm::vec3 m_sunDir{0.0f, 0.7071f, 0.7071f};   // 默认 pitch=-45 指向太阳
    glm::vec3 m_sunColor{0.686f * 0.196f, 0.902f * 0.196f, 0.937f * 0.196f};
    glm::vec3 m_ambient{0.169f * 0.02f, 0.176f * 0.02f, 0.224f * 0.02f};
};