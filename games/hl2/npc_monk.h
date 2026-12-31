#pragma once

#include "Entity.h"
#include <vector>

class npc_monk : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void Destroy(World& world) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;

    void SetScriptedGoal(const glm::vec3& goal, Entity* scheduleOwner = nullptr);
    void ClearScriptedGoal();

    float GetYaw() const { return m_yaw; }
    std::string GetRenderModel() const override { return "models/monk.gltf"; }
    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = 16.0f; out[1] = 36.0f; out[2] = 16.0f;
    }
    int GetRenderEntityType() const override { return 3; }
    int GetAnimState() const override { return m_hasGoal ? 1 : 0; }
    const char* GetAnimName() const override {
        return m_animName.c_str();
    }
    void SetAnimName(const std::string& n) { m_animName = n; }
    void AcceptInput(World& world, const std::string& inputName,
                    Entity* activator, const std::string& param) override;    
private:
    int   m_charId = -1;
    float m_yaw = 0.0f;
    float m_moveSpeed = 130.0f;

    bool      m_hasGoal = false;
    glm::vec3 m_goalPos{0.0f};
    uint32_t  m_scheduleOwnerId = 0;

    std::vector< glm::vec3 > m_path;
    float m_repathTimer = 0.0f;

    std::string m_animName;

    float m_gestureTimer = 0.0f;
};
