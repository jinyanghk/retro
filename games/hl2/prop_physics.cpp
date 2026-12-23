#include "prop_physics.h"
#include "EntityFactory.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include "IAudio.h"

#include <algorithm>
#include <cstring>

void prop_physics::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    // 1. 出生位置
    glm::vec3 spawnPos = m_position;
    if (data.record) spawnPos = data.record->origin;

    // 2. 读模型名
    if (data.properties.contains("model"))
        m_modelName = data.properties["model"].get<std::string>();
    else
        printf("[prop_physics] WARNING: No 'model' key found!\n");

    // 3. 物理尺寸：优先 BBox，退化时按模型名硬编码
    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    if (glm::length(size) < 1.0f) {
        std::string lower = m_modelName;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);

        if      (lower.find("crate")        != std::string::npos) size = glm::vec3(32, 32, 32);
        else if (lower.find("oildrum")      != std::string::npos) size = glm::vec3(28, 48, 28);
        else if (lower.find("barrel")       != std::string::npos) size = glm::vec3(32, 48, 32);
        else if (lower.find("pallet")       != std::string::npos) size = glm::vec3(48, 16, 48);
        else if (lower.find("sawblade")     != std::string::npos) size = glm::vec3(32, 32, 8);
        else if (lower.find("propane_tank") != std::string::npos) size = glm::vec3(24, 24, 48);
        else if (lower.find("car")          != std::string::npos) size = glm::vec3(128, 72, 64);
        else if (lower.find("paintcan")     != std::string::npos) size = glm::vec3(16, 24, 16);
        else                                                       size = glm::vec3(32, 32, 32);
    }
    m_halfExtents = size * 0.5f;
    glm::vec3 boxCenter = spawnPos + glm::vec3(0.0f, m_halfExtents.y, 0.0f);
    m_position = boxCenter;
    
    float half[3]   = { m_halfExtents.x, m_halfExtents.y, m_halfExtents.z };
    float center[3] = { boxCenter.x, boxCenter.y, boxCenter.z };

    const uint32_t kLayerMoving = 1;   // 对应 Jolt Layers::MOVING
    uint32_t id = m_ctx->physics->CreateBox(half, center, 1.0f /*mass*/, kLayerMoving, this);

    if (id == 0) {
        printf("[Prop] ERROR: Failed to create physics body for %s!\n", m_modelName.c_str());
    } else {
        //printf("[Prop] Body %u created for %s\n", id, m_modelName.c_str());
    }
    world.RegisterBody(id, this);

    // 5. 按模型名判定属性
    std::string lower = m_modelName;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);

    if (lower.find("oildrum")    != std::string::npos ||
        lower.find("explosive")  != std::string::npos ||
        lower.find("canister")   != std::string::npos ||
        lower.find("propane")    != std::string::npos) {
        m_isExplosive    = true;
        m_explodeDamage  = 100.0f;
        m_explodeRadius  = 250.0f;
        m_health         = 30.0f;
    } else if (lower.find("crate")   != std::string::npos ||
               lower.find("wood")    != std::string::npos ||
               lower.find("pallet")  != std::string::npos) {
        m_isBreakable = true;
        m_health      = 20.0f;
    }

    //printf("[Prop] Spawned: %s, Breakable:%d, Explosive:%d\n",
    //       m_modelName.c_str(), m_isBreakable, m_isExplosive);
}

void prop_physics::Think(World& world, float dt) {
    if (!HasBody() || m_parentId != 0) return;

    float x = 0, y = 0, z = 0;
    if (m_ctx->physics->GetBodyPosition(m_bodyId, &x, &y, &z)) {
        // box 中心 → 模型原点：减去 halfExtents.y（与 Spawn 的偏移对称）
        m_position = glm::vec3(x, y, z);
    }
}

void prop_physics::Destroy(World& world) {
    //if (HasBody()) {
    //    m_ctx->physics->DestroyBody(m_bodyId);   // 先销毁物理体
    //}
    Entity::Destroy(world);                       // 再解注册（Entity::Destroy 会 UnregisterBody）
}

void prop_physics::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    if (m_exploded) return;

    // 外力冲击（重力枪扔、子弹冲击）
    if (HasBody() && glm::length(force) > 0.001f)
        m_ctx->physics->SetBodyVelocity(m_bodyId, force.x, force.y, force.z);

    if (!m_isExplosive && !m_isBreakable) {
        Entity::TakeDamage(world, amount, attacker, force);
        return;
    }

    m_health -= amount;
    if (m_health > 0.0f) return;

    if (m_isExplosive) {
        Explode(world, attacker);
    } else if (m_isBreakable) {
        float pos[3] = { m_position.x, m_position.y, m_position.z };
        if (m_ctx && m_ctx->audio)
            m_ctx->audio->Play3D("sound/physics/wood/wood_box_break2.wav", pos, 1.0f, false);
        MarkForKill();
    }
}

void prop_physics::Explode(World& world, Entity* attacker) {
    if (m_exploded) return;
    m_exploded = true;

    glm::vec3 blastPos = m_position;
    FireOutput(world, "OnBreak", attacker);

    float pos[3] = { blastPos.x, blastPos.y, blastPos.z };
    if (m_ctx && m_ctx->audio)
        m_ctx->audio->Play3D("sound/weapons/explode3.wav", pos, 1.0f, false);

    world.RadiusDamage(blastPos, m_explodeRadius, m_explodeDamage, 650.0f, this);
    MarkForKill();
}

void prop_physics::AcceptInput(World& world, const std::string& inputName,
                               Entity* activator, const std::string& param) {
    if (inputName == "Break") {
        if (m_exploded) return;
        if (m_isExplosive) {
            Explode(world, activator);
        } else {
            FireOutput(world, "OnBreak", activator);
            if (m_isBreakable) {
                float pos[3] = { m_position.x, m_position.y, m_position.z };
                if (m_ctx && m_ctx->audio)
                    m_ctx->audio->Play3D("sound/physics/wood/wood_box_break2.wav", pos, 1.0f, false);
            }
            MarkForKill();
        }
        return;
    }

    if (inputName == "EnableMotion") {
        m_motionEnabled = true;
        if (HasBody()) m_ctx->physics->SetBodyGravityFactor(m_bodyId, 1.0f);
        return;
    }
    if (inputName == "DisableMotion") {
        m_motionEnabled = false;
        if (HasBody()) m_ctx->physics->SetBodyGravityFactor(m_bodyId, 0.0f);
        return;
    }
    if (inputName == "Sleep") {
        if (HasBody()) m_ctx->physics->SetBodyVelocity(m_bodyId, 0.0f, 0.0f, 0.0f);
        return;
    }
    if (inputName == "Wake") {
        return;
    }
    if (inputName == "SetMass") {
        // IPhysics 无 SetMass，阶段 5 加；先记下
        return;
    }
    //if (inputName == "SetParent") {
        // 阶段 5
    //    return;
    //}
    Entity::AcceptInput(world, inputName, activator, param);
}