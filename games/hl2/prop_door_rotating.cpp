#include "prop_door_rotating.h"
#include "EntityFactory.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast< unsigned char >(a[i])) !=
            std::tolower(static_cast< unsigned char >(b[i]))) {
            return false;
        }
    }
    return true;
}
} // namespace

void prop_door_rotating::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    m_modelName   = data.GetString("model", "");
    m_speed       = data.GetFloat("speed", 100.0f);
    m_distance    = data.GetFloat("distance", 90.0f);
    m_returnDelay = data.GetFloat("returndelay", -1.0f);

    int spawnflags = data.GetInt("spawnflags", 0);
    if (spawnflags & 2048) m_locked = true;       // SF_DOOR_START_LOCKED
    if (spawnflags & 4096) m_distance = -m_distance; // SF_DOOR_REVERSE

    m_closedYaw = m_angles.y;
    m_openYaw   = m_closedYaw + m_distance;

    int spawnPos = data.GetInt("spawnpos", 0);
    if (spawnPos == 1) {
        m_currentYaw = m_openYaw;
        m_state      = 2;
        m_openTimer  = m_returnDelay;
    } else {
        m_currentYaw = m_closedYaw;
        m_state      = 0;
    }
    m_angles.y = m_currentYaw;

    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    if (size.x > 0.1f && size.y > 0.1f && size.z > 0.1f) {
        m_halfExtents = size * 0.5f;
        m_localCenterOffset = (m_bboxMins + m_bboxMaxs) * 0.5f;
    }

    if (m_ctx && m_ctx->physics) {
        float half[3] = { m_halfExtents.x, m_halfExtents.y, m_halfExtents.z };
        float center[3] = { m_position.x, m_position.y, m_position.z };
        uint32_t body = m_ctx->physics->CreateBox(half, center, 50.0f, 0, this);
        if (body != 0) {
            world.RegisterBody(body, this);
            m_ctx->physics->SetBodyGravityFactor(body, 0.0f);
            SyncPhysicsBody();
        }
    }
}

void prop_door_rotating::SyncPhysicsBody() {
    if (!HasBody() || !m_ctx || !m_ctx->physics) return;

    float deltaYaw = glm::radians(m_currentYaw - m_closedYaw);
    glm::mat4 rot = glm::rotate(glm::mat4(1.0f), deltaYaw, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 rotatedCenter = m_position + glm::vec3(rot * glm::vec4(m_localCenterOffset, 0.0f));

    m_ctx->physics->SetBodyPosition(m_bodyId, rotatedCenter.x, rotatedCenter.y, rotatedCenter.z);
    m_ctx->physics->SetBodyVelocity(m_bodyId, 0.0f, 0.0f, 0.0f);
}

void prop_door_rotating::Think(World& world, float dt) {
    if (m_state == 1) { // opening
        float diff = m_openYaw - m_currentYaw;
        float step = m_speed * dt;
        if (std::fabs(diff) <= step || std::fabs(diff) < 0.1f) {
            m_currentYaw = m_openYaw;
            m_angles.y   = m_currentYaw;
            m_state      = 2;
            m_openTimer  = m_returnDelay;
            SyncPhysicsBody();
            FireOutput(world, "OnFullyOpen", nullptr);
        } else {
            m_currentYaw += (diff > 0.0f ? 1.0f : -1.0f) * step;
            m_angles.y    = m_currentYaw;
            SyncPhysicsBody();
        }
    } else if (m_state == 2 && m_returnDelay >= 0.0f) {
        m_openTimer -= dt;
        if (m_openTimer <= 0.0f) {
            m_state = 3;
            FireOutput(world, "OnClose", nullptr);
        }
    } else if (m_state == 3) { // closing
        float diff = m_closedYaw - m_currentYaw;
        float step = m_speed * dt;
        if (std::fabs(diff) <= step || std::fabs(diff) < 0.1f) {
            m_currentYaw = m_closedYaw;
            m_angles.y   = m_currentYaw;
            m_state      = 0;
            SyncPhysicsBody();
            FireOutput(world, "OnFullyClosed", nullptr);
        } else {
            m_currentYaw += (diff > 0.0f ? 1.0f : -1.0f) * step;
            m_angles.y    = m_currentYaw;
            SyncPhysicsBody();
        }
    }
}

void prop_door_rotating::AcceptInput(World& world, const std::string& inputName,
                                     Entity* activator, const std::string& param) {
    if (IEquals(inputName, "Open")) {
        if (m_locked) {
            FireOutput(world, "OnLockedUse", activator);
            return;
        }
        if (m_state == 1 || m_state == 2) return;
        m_state = 1;
        FireOutput(world, "OnOpen", activator);
        return;
    }
    if (IEquals(inputName, "Close")) {
        if (m_locked || m_state == 0 || m_state == 3) return;
        m_state = 3;
        FireOutput(world, "OnClose", activator);
        return;
    }
    if (IEquals(inputName, "Toggle")) {
        if (m_state == 0 || m_state == 3) AcceptInput(world, "Open", activator, param);
        else AcceptInput(world, "Close", activator, param);
        return;
    }
    if (IEquals(inputName, "Lock"))   { m_locked = true;  return; }
    if (IEquals(inputName, "Unlock")) { m_locked = false; return; }
    if (IEquals(inputName, "SetSpeed")) {
        m_speed = static_cast< float >(std::atof(param.c_str()));
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
