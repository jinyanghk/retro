#pragma once

#include "Entity.h"
#include <string>

class point_angularvelocitysensor : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

private:
    void Evaluate(World& world, Entity* activator, bool forceFire);

    std::string m_targetEntityName;
    float m_threshold = 0.0f;
    glm::vec3 m_prevAngles{0.0f};
    float m_lastAngVel = 0.0f;
    bool  m_hasPrev = false;
    int   m_lastState = 0; // -1 = less, 0 = equal, 1 = greater
};
