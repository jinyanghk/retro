#pragma once

#include "Entity.h"
#include <vector>

class npc_zombie_torso : public Entity {
public:
    enum class AIState { Idle, Chase, Attack, Dead };

    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void Destroy(World& world) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;

    float GetYaw() const { return m_yaw; }
    std::string GetRenderModel() const override { return "models/zombie/classic_torso.gltf"; }
    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = 16.0f; out[1] = 12.0f; out[2] = 16.0f;
    }
    int GetRenderEntityType() const override { return 3; }
    int GetAnimState() const override {
        if (m_state == AIState::Idle)   return 0;
        if (m_state == AIState::Chase)  return 1;
        if (m_state == AIState::Attack) return 2;
        return 4;
    }

private:
    void UpdateNavigation(World& world, const glm::vec3& targetPos, float dt);

    int m_charId = -1;
    AIState m_state = AIState::Idle;
    float m_yaw = 0.0f;

    float m_moveSpeed = 55.0f;
    float m_aggroRange = 750.0f;
    float m_attackRange = 48.0f;
    float m_attackDamage = 10.0f;
    float m_attackCooldown = 0.0f;

    std::vector< glm::vec3 > m_path;
    float m_repathTimer = 0.0f;
};
