// games/hl2/func_door.cpp
#include "func_door.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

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

// Convert Hammer/Source movedir ("pitch yaw roll" in degrees) to engine Y-up unit vector
glm::vec3 ParseMoveDirAngles(const std::string& md) {
    float pitch = 0.0f, yaw = 0.0f, roll = 0.0f;
    std::sscanf(md.c_str(), "%f %f %f", &pitch, &yaw, &roll);

    // Source special vertical conventions
    if (std::fabs(pitch - (-1.0f)) < 0.01f) return glm::vec3(0.0f,  1.0f, 0.0f); // Up
    if (std::fabs(pitch - (-2.0f)) < 0.01f) return glm::vec3(0.0f, -1.0f, 0.0f); // Down

    float pRad = glm::radians(pitch);
    float yRad = glm::radians(yaw);
    float cp   = std::cos(pRad);

    // Engine Y-up: yaw 0 -> +X, yaw 90 -> +Z, negative pitch -> +Y
    glm::vec3 dir(
        cp * std::cos(yRad),
        -std::sin(pRad),
        cp * std::sin(yRad)
    );
    float len = glm::length(dir);
    return (len > 1e-4f) ? (dir / len) : glm::vec3(1.0f, 0.0f, 0.0f);
}
} // namespace

void func_door::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_speed = data.GetFloat("speed", 100.0f);
    m_lip   = data.GetFloat("lip", 0.0f);
    m_wait  = data.GetFloat("wait", 4.0f);

    int spawnflags = data.GetInt("spawnflags", 0);
    if (spawnflags & 2048) m_locked = true; // SF_DOOR_START_LOCKED
    if (spawnflags & 256)  m_wait = -1.0f;  // SF_DOOR_NO_AUTO_RETURN (Toggle)

    m_moveDir = ParseMoveDirAngles(data.GetString("movedir", "0 0 0"));

    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    float travel = std::fabs(m_moveDir.x) * size.x +
                   std::fabs(m_moveDir.y) * size.y +
                   std::fabs(m_moveDir.z) * size.z;
    if (travel < 1.0f) travel = 64.0f;
    travel -= m_lip; // In Source, positive lip leaves that much protruding when open

    m_closedPos = m_position;
    m_openPos   = m_closedPos + m_moveDir * travel;

    int spawnPos = data.GetInt("spawnpos", 0);
    if (spawnPos == 1) {
        m_position = m_openPos;
        m_state = 2;
        m_openTimer = m_wait;
    } else {
        m_state = 0;
    }

    float half[3] = { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f };
    if (m_ctx && m_ctx->physics && half[0] > 0.1f && half[1] > 0.1f && half[2] > 0.1f) {
        float center[3] = { m_position.x, m_position.y, m_position.z };
        uint32_t body = m_ctx->physics->CreateBox(half, center, 50.0f, 0, this);
        if (body) {
            world.RegisterBody(body, this);
            m_ctx->physics->SetBodyGravityFactor(body, 0.0f);
        }
    }
}

void func_door::Think(World& world, float dt) {
    auto syncBody = [&]() {
        if (HasBody() && m_ctx && m_ctx->physics) {
            m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y, m_position.z);
            m_ctx->physics->SetBodyVelocity(m_bodyId, 0.0f, 0.0f, 0.0f);
        }
    };

    if (m_state == 1) {  // opening
        glm::vec3 toOpen = m_openPos - m_position;
        float dist = glm::length(toOpen);
        float step = m_speed * dt;
        if (dist <= step || dist < 0.1f) {
            m_position = m_openPos;
            m_state = 2;
            m_openTimer = m_wait;
            syncBody();
            FireOutput(world, "OnFullyOpen", nullptr);
        } else {
            m_position += (toOpen / dist) * step;
            syncBody();
        }
    } else if (m_state == 2 && m_wait >= 0.0f) {
        m_openTimer -= dt;
        if (m_openTimer <= 0.0f) {
            m_state = 3;
            FireOutput(world, "OnClose", nullptr);
        }
    } else if (m_state == 3) {  // closing
        glm::vec3 toClosed = m_closedPos - m_position;
        float dist = glm::length(toClosed);
        float step = m_speed * dt;
        if (dist <= step || dist < 0.1f) {
            m_position = m_closedPos;
            m_state = 0;
            syncBody();
            FireOutput(world, "OnFullyClosed", nullptr);
        } else {
            m_position += (toClosed / dist) * step;
            syncBody();
        }
    }
}

void func_door::AcceptInput(World& world, const std::string& inputName,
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
        m_speed = static_cast<float>(std::atof(param.c_str()));
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
