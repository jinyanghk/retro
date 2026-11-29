#include "EntityFuncPhysbox.h"
#include "../EntityFactory.h"
#include "../World.h"
#include "Physics.h"

REGISTER_ENTITY("func_physbox", EntityFuncPhysbox);

void EntityFuncPhysbox::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    // 1. 使用包围盒计算大小和中心点
    glm::vec3 center = (m_bboxMins + m_bboxMaxs) * 0.5f;
    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    
    // 兜底，防止地图里没写包围盒变成 0
    m_halfExtents = glm::max(size * 0.5f, glm::vec3(2.0f));
    m_position = center;

    // 2. 创建动态物理刚体
    JPH::BodyID id = CreatePhysBox(center.x, center.y, center.z,
                                   m_halfExtents.x, m_halfExtents.y, m_halfExtents.z);
    world.RegisterBody(id, this);
}

void EntityFuncPhysbox::Think(World& world, float dt) {
    if (!HasBody()) return;

    // 同步刚体位置
    float x, y, z;
    if (GetBodyPosition(m_bodyId, x, y, z)) {
        m_position = glm::vec3(x, y, z);
    }
}

void EntityFuncPhysbox::Destroy(World& world) {
    if (HasBody()) {
        DestroyBodySafe(m_bodyId);
    }
    Entity::Destroy(world);
}

void EntityFuncPhysbox::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    // 受到击打时给物理冲量
    if (HasBody() && glm::length(force) > 0.001f) {
        SetBodyVelocity(m_bodyId, force.x, force.y, force.z);
    }
    Entity::TakeDamage(world, amount, attacker, force);
}