// games/hl2/func_door.h
#pragma once
#include "Entity.h"
#include <glm/glm.hpp>

class func_door : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

private:
    glm::vec3 m_closedPos{0.0f};
    glm::vec3 m_openPos{0.0f};
    glm::vec3 m_moveDir{1.0f, 0.0f, 0.0f};
    float m_speed = 100.0f;
    float m_lip = 0.0f;
    float m_wait = 4.0f;
    float m_openTimer = -1.0f;
    int   m_state = 0;   // 0=closed, 1=opening, 2=open, 3=closing
    bool  m_locked = false;
};