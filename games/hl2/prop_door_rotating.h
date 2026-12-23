#pragma once

#include "Entity.h"
#include <string>

class prop_door_rotating : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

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

private:
    void SyncPhysicsBody();

    std::string m_modelName;
    glm::vec3 m_halfExtents{16.0f, 48.0f, 4.0f};
    glm::vec3 m_localCenterOffset{0.0f}; // Offset from hinge origin to physics box center

    float m_speed       = 100.0f; // Degrees per second
    float m_distance    = 90.0f;  // Sweep angle in degrees
    float m_returnDelay = -1.0f;  // Seconds before auto-closing (-1 = stay open)
    float m_openTimer   = 0.0f;

    float m_closedYaw   = 0.0f;
    float m_openYaw     = 90.0f;
    float m_currentYaw  = 0.0f;

    int   m_state       = 0;      // 0=closed, 1=opening, 2=open, 3=closing
    bool  m_locked      = false;
};
