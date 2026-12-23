#pragma once

#include "Entity.h"

class prop_physics : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void Destroy(World& world) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;
    bool CanBePickedUp() const override { return m_canPickup && HasBody(); }

    glm::vec3 GetHalfExtents() const { return m_halfExtents; }

    std::string GetRenderModel() const override {
        if (m_modelName.size() > 4 && m_modelName.substr(m_modelName.size() - 4) == ".mdl") {
            return m_modelName.substr(0, m_modelName.size() - 4) + ".gltf";
        }
        return m_modelName;
    }
    
    bool IsExplosive() const { return m_isExplosive; }

    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
    bool IsMotionEnabled() const { return m_motionEnabled; }

    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = m_halfExtents.x;
        out[1] = m_halfExtents.y;
        out[2] = m_halfExtents.z;
    }

protected:
    glm::vec3 m_halfExtents{16.0f};

private:
    void Explode(World& world, Entity* attacker);

    std::string m_modelName;
    bool m_canPickup = true;

    // 爆炸属性直接内置，不需要子类
    bool m_isExplosive = false;
    bool m_exploded = false;
    float m_explodeDamage = 0.0f;
    float m_explodeRadius = 0.0f;
    bool m_isBreakable = false;

    bool m_motionEnabled = true;
};