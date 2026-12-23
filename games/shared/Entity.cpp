#include "Entity.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"

#include <glm/gtc/matrix_transform.hpp>

#include <sstream>
#include <cctype>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}
} // namespace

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

    if (IEquals(inputName, "Kill")) {
        MarkForKill();
        return;
    }
    if (IEquals(inputName, "KillHierarchy")) {
        world.KillHierarchy(this);
        return;
    }
    if (IEquals(inputName, "Enable"))  { m_enabled = true;  return; }
    if (IEquals(inputName, "Disable")) { m_enabled = false; return; }
    if (IEquals(inputName, "Toggle"))  { m_enabled = !m_enabled; return; }

    if (IEquals(inputName, "FireUser1")) { FireOutput(world, "OnUser1", activator, param); return; }
    if (IEquals(inputName, "FireUser2")) { FireOutput(world, "OnUser2", activator, param); return; }
    if (IEquals(inputName, "FireUser3")) { FireOutput(world, "OnUser3", activator, param); return; }
    if (IEquals(inputName, "FireUser4")) { FireOutput(world, "OnUser4", activator, param); return; }

    if (IEquals(inputName, "AddOutput")) {
        world.AddOutput(*this, param);
        return;
    }

    if (IEquals(inputName, "SetParent")) {
        Entity* parent = nullptr;
        if (IEquals(param, "!activator") || IEquals(param, "!caller")) {
            parent = activator;
        } else if (IEquals(param, "!self")) {
            parent = this;
        } else {
            auto v = world.ResolveTargets(param, activator, this);
            if (!v.empty()) parent = v[0];
        }

        if (parent && parent != this) {
            // Cycle guard: ensure 'this' is not already an ancestor of 'parent'
            bool createsCycle = false;
            uint32_t walkId = parent->m_parentId;
            int guard = 0;
            while (walkId != 0 && guard++ < 64) {
                if (walkId == m_id) {
                    createsCycle = true;
                    break;
                }
                Entity* anc = world.GetEntityById(walkId);
                walkId = anc ? anc->m_parentId : 0;
            }

            if (!createsCycle) {
                m_parentId = parent->GetId();
                glm::vec3 pAng = parent->GetAngles();
                glm::mat4 pRot(1.0f);
                pRot = glm::rotate(pRot, glm::radians(pAng.y), glm::vec3(0.0f, 1.0f, 0.0f));
                pRot = glm::rotate(pRot, glm::radians(pAng.x), glm::vec3(1.0f, 0.0f, 0.0f));
                pRot = glm::rotate(pRot, glm::radians(pAng.z), glm::vec3(0.0f, 0.0f, 1.0f));

                glm::vec3 worldDelta = m_position - parent->GetPosition();
                m_parentOffset = glm::vec3(glm::transpose(pRot) * glm::vec4(worldDelta, 0.0f));
                m_parentAngleOffset = m_angles - pAng;

                if (HasBody() && m_ctx && m_ctx->physics) {
                    m_ctx->physics->SetBodyGravityFactor(m_bodyId, 0.0f);
                    m_ctx->physics->SetBodyVelocity(m_bodyId, 0.0f, 0.0f, 0.0f);
                }
            }

        }
        return;
    }

    if (IEquals(inputName, "ClearParent")) {
        m_parentId = 0;
        if (HasBody() && m_ctx && m_ctx->physics) {
            m_ctx->physics->SetBodyGravityFactor(m_bodyId, 1.0f);
        }
        return;
    }
}