#include "prop_physics.h"
#include "../EntityFactory.h"
#include "../World.h"
#include "Physics.h"
#include "Audio.h"
#include <algorithm>

// 👈 统一接管所有 HL2 的物理道具
REGISTER_ENTITY("prop_physics", prop_physics);

void prop_physics::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    // 1. 直接用 record 里的真实原点
    glm::vec3 spawnPos = m_position; 
    if (data.record) {
        spawnPos = data.record->origin;
    }

    // 真正的读取逻辑：
    if (data.properties.contains("model")) {
        m_modelName = data.properties["model"].get<std::string>();
    } else {
        printf("[prop_physics] WARNING: No 'model' key found in properties!\n");
    }

    // 2. 读取物理尺寸
    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    
    // 👈 如果 BBox 算出来是 0（因为地图没导），我们按模型名字强行指定尺寸
    if (glm::length(size) < 1.0f) {
        std::string lower = m_modelName;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);

        if (lower.find("crate") != std::string::npos) {
            size = glm::vec3(32.0f, 32.0f, 32.0f); // 木箱
        } else if (lower.find("oildrum") != std::string::npos) {
            size = glm::vec3(28.0f, 48.0f, 28.0f); // 油桶
        } else if (lower.find("barrel") != std::string::npos) {
            size = glm::vec3(32.0f, 48.0f, 32.0f); // 普通桶
        } else if (lower.find("pallet") != std::string::npos) {
            size = glm::vec3(48.0f, 16.0f, 48.0f); // 木托盘
        } else if (lower.find("sawblade") != std::string::npos) {
            size = glm::vec3(32.0f, 32.0f, 8.0f);  // 锯片（薄）
        } else if (lower.find("propane_tank") != std::string::npos) {
            size = glm::vec3(24.0f, 24.0f, 48.0f); // 丙烷罐
        } else if (lower.find("car") != std::string::npos) {
            size = glm::vec3(128.0f, 72.0f, 64.0f); // 汽车（巨大）
        } else if (lower.find("paintcan") != std::string::npos) {
            size = glm::vec3(16.0f, 24.0f, 16.0f); // 油漆桶
        } else {
            size = glm::vec3(32.0f, 32.0f, 32.0f); // 其他杂物默认
        }
    }
    m_halfExtents = size * 0.5f;
    m_position = spawnPos;

    // 3. 创建物理刚体
    JPH::BodyID id = CreatePhysBox(spawnPos.x, spawnPos.y, spawnPos.z,
                                   m_halfExtents.x, m_halfExtents.y, m_halfExtents.z);
    world.RegisterBody(id, this);

    //printf("[EntityProp] Spawned %s at (%.1f, %.1f, %.1f)\n", 
    //       m_modelName.c_str(), spawnPos.x, spawnPos.y, spawnPos.z);
    if (data.properties.contains("model")) {
        m_modelName = data.properties["model"].get<std::string>();
        //printf("[prop_physics] Spawned with model: %s\n", m_modelName.c_str());
    } else {
        printf("[prop_physics] WARNING: No model property found!\n");
    }
}

void prop_physics::Think(World& world, float dt) {
    if (!HasBody()) return;

    // 同步物理刚体的位置到实体
    float x, y, z;
    if (GetBodyPosition(m_bodyId, x, y, z)) {
        m_position = glm::vec3(x, y, z);
    }
}

void prop_physics::Destroy(World& world) {
    if (HasBody()) {
        DestroyBodySafe(m_bodyId);
    }
    Entity::Destroy(world);
}

void prop_physics::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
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

void prop_physics::Explode(World& world, Entity* attacker) {
    if (m_exploded) return;
    m_exploded = true;

    glm::vec3 blastPos = m_position;
    FireOutput(world, "OnBreak", attacker);
    
    // 播放爆炸音效
    if (g_pGlobalAudio && g_pGlobalAudio->bufExplosion) {
        // 👈 换成 Play3D，传入爆炸位置，音量给大一点 (1.0f)
        Play3D(g_pGlobalAudio->bufExplosion, blastPos, 1.0f);
    }

    // 伤害与冲击力
    world.RadiusDamage(blastPos, m_explodeRadius, m_explodeDamage, 650.0f, this);
    MarkForKill();
}