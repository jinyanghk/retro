#pragma once
#include "../Entity.h"

// 👈 func_physbox 是地图编辑器里刷出来的纯几何物理块，通常没有模型
class EntityFuncPhysbox : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void Destroy(World& world) override;
    void TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) override;

    glm::vec3 GetHalfExtents() const { return m_halfExtents; }

protected:
    glm::vec3 m_halfExtents{16.0f};
};