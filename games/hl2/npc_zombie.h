#pragma once

#include "Entity.h"
#include <vector>

class npc_zombie : public Entity {
public:
    enum class AIState { Idle, Chase, Attack, Dead };

    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void Destroy(World& world) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;

    AIState GetAIState() const { return m_state; }
    float GetYaw() const { return m_yaw; }

    int GetRenderState() const {
        if (m_state == AIState::Idle) return 0;
        if (m_state == AIState::Chase) return 1;
        if (m_state == AIState::Attack) return 2;
        if (m_state == AIState::Dead) return 4;
        return 0;
    }

    const char* GetAnimName() const override {
        if (m_state == AIState::Chase)  return "a_walk2";
        if (m_state == AIState::Attack) return "attackD";
        if (m_state == AIState::Dead)   return "ragdoll";
        return "Idle01";
    }

    bool IsZombie() const { return true; } // 👈 加上这句！
    const std::vector<glm::vec3>& GetPath() const { return m_path; }
    int GetPathIndex() const { return (int)m_path.size() > 0 ? 0 : -1; } // 简化，直接看整个 path
    std::string GetRenderModel() const override {
        // HL2 经典丧尸的默认模型路径
        return "models/zombie/classic.gltf"; 
    }

    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = 16.0f; out[1] = 22.5f; out[2] = 16.0f;
    }
    int GetRenderEntityType() const override { return 3; }
    
    int GetAnimState() const override {
        if (m_state == AIState::Idle) return 0;
        if (m_state == AIState::Chase) return 1;
        if (m_state == AIState::Attack) return 2;
        if (m_state == AIState::Dead) return 4;
        return 0;
    }

private:
    void UpdateNavigation(World& world, const glm::vec3& targetPos, float dt);

    int m_charId = -1;
    AIState m_state = AIState::Idle;
    float m_yaw = 0.0f;

    float m_moveSpeed = 95.0f;
    float m_aggroRange = 850.0f;
    float m_attackRange = 58.0f;
    float m_attackDamage = 15.0f;
    float m_attackCooldown = 0.0f;

    std::vector<glm::vec3> m_path;
    float m_repathTimer = 0.0f;
};
