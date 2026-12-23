#pragma once

#include "Entity.h"
#include <string>
#include <vector>

class npc_headcrab : public Entity {
public:
    enum class AIState { Idle, Chase, Leap, Dead };

    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void Destroy(World& world) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;

    float GetYaw() const { return m_yaw; }
    std::string GetRenderModel() const override { return m_modelPath; }
    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = 10.0f; out[1] = 8.0f; out[2] = 10.0f;
    }
    int GetRenderEntityType() const override { return 3; }
    int GetAnimState() const override {
        if (m_state == AIState::Idle)  return 0;
        if (m_state == AIState::Chase) return 1;
        if (m_state == AIState::Leap)  return 2;
        return 4;
    }

protected:
    void UpdateNavigation(World& world, const glm::vec3& targetPos, float dt);

    std::string m_modelPath = "models/headcrabclassic.gltf";
    int   m_charId = -1;
    AIState m_state = AIState::Idle;
    float m_yaw = 0.0f;

    float m_moveSpeed = 145.0f;
    float m_aggroRange = 800.0f;
    float m_leapRange = 190.0f;
    float m_biteRange = 42.0f;
    float m_attackDamage = 10.0f;
    float m_attackCooldown = 0.0f;
    float m_leapTimer = 0.0f;
    glm::vec3 m_leapVel{0.0f};

    std::vector< glm::vec3 > m_path;
    float m_repathTimer = 0.0f;
};
