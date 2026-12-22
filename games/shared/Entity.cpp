#include "Entity.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"

#include <sstream>

// ============================================================================
// EntitySpawnData 访问器（不变）
// ============================================================================

std::string EntitySpawnData::GetString(const std::string& key, const std::string& def) const {
    if (properties.contains(key)) {
        const auto& val = properties[key];
        if (val.is_string())         return val.get<std::string>();
        if (val.is_number_integer()) return std::to_string(val.get<int>());
        if (val.is_number_float())   return std::to_string(val.get<float>());
    }
    return def;
}

float EntitySpawnData::GetFloat(const std::string& key, float def) const {
    if (properties.contains(key)) {
        const auto& val = properties[key];
        if (val.is_number()) return val.get<float>();
        if (val.is_string()) {
            try { return std::stof(val.get<std::string>()); } catch (...) {}
        }
    }
    return def;
}

int EntitySpawnData::GetInt(const std::string& key, int def) const {
    if (properties.contains(key)) {
        const auto& val = properties[key];
        if (val.is_number()) return val.get<int>();
        if (val.is_string()) {
            try { return std::stoi(val.get<std::string>()); } catch (...) {}
        }
    }
    return def;
}

glm::vec3 EntitySpawnData::GetVec3(const std::string& key, const glm::vec3& def) const {
    std::string str = GetString(key, "");
    if (str.empty()) return def;
    glm::vec3 out = def;
    std::istringstream iss(str);
    if (iss >> out.x >> out.y >> out.z) return out;
    return def;
}

// ============================================================================
// Entity 生命周期
// ============================================================================

void Entity::Spawn(World& world, const EntitySpawnData& data) {
    if (!data.record) return;

    m_classname = data.record->classname;

    glm::vec3 finalPos = data.GetVec3("origin", data.record->origin);
    if (glm::length(finalPos) < 0.1f && glm::length(data.record->origin) > 1.0f)
        finalPos = data.record->origin;

    m_position = finalPos;
    m_angles   = data.GetVec3("angles", data.record->angles);
    m_bboxMins = data.record->bboxMins;
    m_bboxMaxs = data.record->bboxMaxs;

    m_targetname = data.GetString("targetname", "");
    m_health     = data.GetFloat("health", 0.0f);
}

void Entity::Destroy(World& world) {
    if (m_bodyId != 0) {
        uint32_t id = m_bodyId;
        m_bodyId = 0;
        world.UnregisterBody(id);
        if (m_ctx && m_ctx->physics)
            m_ctx->physics->DestroyBody(id);
    }
}

void Entity::TakeDamage(World& world, float amount, Entity* attacker, const glm::vec3& force) {
    if (m_health <= 0.0f) return;
    m_health -= amount;
    if (m_health <= 0.0f) {
        m_health = 0.0f;
        FireOutput(world, "OnBreak", attacker);
        FireOutput(world, "OnDeath", attacker);
        MarkForKill();
    }
}

void Entity::FireOutput(World& world, const std::string& outputName,
                        Entity* activator, const std::string& overrideParam) {
    world.FireLogicEventFrom(this, outputName, activator, overrideParam);
}

void Entity::AcceptInput(World& world, const std::string& inputName,
                         Entity* activator, const std::string& param) {
    if (World::s_ioDebug) {
        printf("[Entity] %s (%s) AcceptInput '%s'%s%s\n",
               m_classname.c_str(), m_targetname.c_str(), inputName.c_str(),
            param.empty() ? "" : " param=", param.c_str());
    }

    if (inputName == "Kill") {
        MarkForKill();
        return;
    }
    if (inputName == "KillHierarchy") {
        world.KillHierarchy(this);
        return;
    }
    if (inputName == "Enable")  { m_enabled = true;  return; }
    if (inputName == "Disable") { m_enabled = false; return; }
    if (inputName == "Toggle")  { m_enabled = !m_enabled; return; }

    if (inputName == "FireUser1") { FireOutput(world, "OnUser1", activator, param); return; }
    if (inputName == "FireUser2") { FireOutput(world, "OnUser2", activator, param); return; }
    if (inputName == "FireUser3") { FireOutput(world, "OnUser3", activator, param); return; }
    if (inputName == "FireUser4") { FireOutput(world, "OnUser4", activator, param); return; }

    if (inputName == "AddOutput") {
        world.AddOutput(*this, param);
        return;
    }
    // 子类未处理；基类默认什么也不做

    if (inputName == "SetParent") {
        // param 是 parent targetname 或 "!activator"
        Entity* parent = nullptr;
        if (param == "!activator") parent = activator;
        else {
            auto v = world.FindEntitiesByName(param);
            if (!v.empty()) parent = v[0];
        }
        if (parent) {
            m_parentId = parent->GetId();
            m_parentOffset = m_position - parent->GetPosition();
        }
        if (HasBody() && m_ctx && m_ctx->physics)
            m_ctx->physics->SetBodyGravityFactor(m_bodyId, 0.0f);
        
        return;
    }
    if (inputName == "ClearParent") {
        m_parentId = 0;

        if (HasBody() && m_ctx && m_ctx->physics)
            m_ctx->physics->SetBodyGravityFactor(m_bodyId, 1.0f);

        return;
    }    
}