#pragma once

#include "Entity.h"

class npc_crow : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    std::string GetRenderModel() const override { return "models/crow.gltf"; }
    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = 6.0f; out[1] = 6.0f; out[2] = 6.0f;
    }
    int GetRenderEntityType() const override { return 3; }
    int GetAnimState() const override { return m_flying ? 1 : 0; }

private:
    void StartFlying();

    bool  m_flying = false;
    float m_flyTimer = 0.0f;
    glm::vec3 m_flyVel{0.0f};
};
