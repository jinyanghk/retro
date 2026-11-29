#include "EntityPropPhysics.h"
#include "../EntityFactory.h"
#include "../World.h"
#include "Physics.h"
#include "Audio.h"
#include <algorithm>

// 👈 统一接管所有 HL2 的物理道具
REGISTER_ENTITY("prop_physics", EntityPropPhysics);
REGISTER_ENTITY("prop_physics_multiplayer", EntityPropPhysics);
REGISTER_ENTITY("prop_physics_override", EntityPropPhysics);

void EntityPropPhysics::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    // 1. 读取模型名字
    m_modelName = data.GetString("model", "");
    std::string lowerModel = m_modelName;
    std::transform(lowerModel.begin(), lowerModel.end(), lowerModel.begin(), ::tolower);

    // 2. 暴力识别（保留你之前的猜测逻辑）
    if (m_modelName.empty() || m_modelName == "NULL") {
        // 👈 强行把所有没名字的物理道具变成木箱
        m_modelName = "woodcrate";
        m_isExplosive = false;
        //printf("[EntityProp] Guessed model: woodcrate from BBox\n");
    } else {
        m_isExplosive = (lowerModel.find("explosive") != std::string::npos) || 
                        (lowerModel.find("oildrum") != std::string::npos);
    }

    if (m_isExplosive) {
        if (m_health <= 0.0f) m_health = 30.0f;
        m_explodeDamage = data.GetFloat("ExplodeDamage", 120.0f);
        m_explodeRadius = data.GetFloat("ExplodeRadius", 250.0f);
    } else {
        if (m_health <= 0.0f) m_health = 100.0f;
    }

    // 3. 👈 核心修复：直接使用地图里读出来的真实坐标！
    glm::vec3 spawnCenter = m_position; 
    
    // 如果地图里坐标真的是 0，用包围盒中心兜底
    if (glm::length(spawnCenter) < 0.1f) {
        spawnCenter = (m_bboxMins + m_bboxMaxs) * 0.5f;
    }
    m_position = spawnCenter;

    // 4. 计算大小
    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    if (glm::length(size) < 1.0f) {
        if (m_isExplosive) size = glm::vec3(28.0f, 44.0f, 28.0f);
        else size = glm::vec3(32.0f, 32.0f, 32.0f);
    }
    m_halfExtents = size * 0.5f;

    // 5. 创建物理刚体
    JPH::BodyID id = CreatePhysBox(spawnCenter.x, spawnCenter.y, spawnCenter.z,
                                   m_halfExtents.x, m_halfExtents.y, m_halfExtents.z);
    world.RegisterBody(id, this);
    
    //printf("[EntityProp] Spawned %s at (%.1f, %.1f, %.1f)\n", 
    //       m_modelName.c_str(), spawnCenter.x, spawnCenter.y, spawnCenter.z);
}

void EntityPropPhysics::Think(World& world, float dt) {
    if (!HasBody()) return;

    // 同步物理刚体的位置到实体
    float x, y, z;
    if (GetBodyPosition(m_bodyId, x, y, z)) {
        m_position = glm::vec3(x, y, z);
    }
}

void EntityPropPhysics::Destroy(World& world) {
    if (HasBody()) {
        DestroyBodySafe(m_bodyId);
    }
    Entity::Destroy(world);
}

void EntityPropPhysics::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    if (m_exploded) return;

    // 受到物理冲击（比如被子弹打，或者被重力枪扔）
    if (HasBody() && glm::length(force) > 0.001f) {
        SetBodyVelocity(m_bodyId, force.x, force.y, force.z);
    }

    if (!m_isExplosive) {
        Entity::TakeDamage(world, amount, attacker, force);
        return;
    }

    m_health -= amount;
    if (m_health <= 0.0f) {
        Explode(world, attacker);
    }
}

void EntityPropPhysics::Explode(World& world, Entity* attacker) {
    if (m_exploded) return;
    m_exploded = true;

    glm::vec3 blastPos = m_position;
    FireOutput(world, "OnBreak", attacker);
    
    // 播放爆炸音效
    if (g_pGlobalAudio && g_pGlobalAudio->sndExplosion) {
        Mix_PlayChannel(-1, g_pGlobalAudio->sndExplosion, 0);
    }

    // 伤害与冲击力
    world.RadiusDamage(blastPos, m_explodeRadius, m_explodeDamage, 650.0f, this);
    MarkForKill();
}