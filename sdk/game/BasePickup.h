#pragma once

#include "Entity.h"
#include <string>

class BasePickup : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;

    std::string GetRenderModel() const override {
        if (m_modelName.size() > 4 && m_modelName.substr(m_modelName.size() - 4) == ".mdl") {
            return m_modelName.substr(0, m_modelName.size() - 4) + ".gltf";
        }
        return m_modelName;
    }

    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = m_halfExtents.x;
        out[1] = m_halfExtents.y;
        out[2] = m_halfExtents.z;
    }

protected:
    // Return true if pickup was consumed by the player
    virtual bool OnPickup(World& world) = 0;

    std::string m_modelName;
    glm::vec3   m_halfExtents{10.0f, 10.0f, 10.0f};
    float       m_pickupRadius = 36.0f;
    bool        m_isWeaponPickup = false;
};
