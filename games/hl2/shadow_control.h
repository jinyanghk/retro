#pragma once
#include "Entity.h"
#include <glm/glm.hpp>

class shadow_control : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    const glm::vec3& GetShadowColor() const { return m_shadowColor; }
    const glm::vec3& GetShadowDir() const { return m_shadowDir; }
    float GetShadowDistance() const { return m_shadowDistance; }

private:
    glm::vec3 m_shadowColor{0.5f, 0.5f, 0.5f};
    glm::vec3 m_shadowDir{0.0f, -1.0f, 0.0f};
    float     m_shadowDistance = 256.0f;
};