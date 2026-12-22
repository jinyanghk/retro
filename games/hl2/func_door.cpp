// games/hl2/func_door.cpp
#include "func_door.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include <cmath>
#include <cstdlib>

void func_door::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_speed = data.GetFloat("speed", 100.0f);
    m_lip   = data.GetFloat("lip", 0.0f);
    m_wait  = data.GetFloat("wait", 4.0f);

    // movedir
    std::string md = data.GetString("movedir", "0 0 0");
    float mx = 0, my = 0, mz = 0;
    sscanf(md.c_str(), "%f %f %f", &mx, &my, &mz);
    // Source movedir 是 0..8 枚举编码，这里简化：如果非零当方向向量
    if (mx == 0 && my == 0 && mz == 0) {
        // 默认沿 -Z（Y-up 下是 -Z？Source 是 +X/-X/+Y/-Y/+Z/-Z 枚举）
        m_moveDir = glm::vec3(0.0f, 0.0f, 1.0f);
    } else {
        m_moveDir = glm::normalize(glm::vec3(mx, my, mz));
    }

    // 门尺寸：从 bbox 算 travel（简化：travel = bbox 沿 moveDir 的长度 + lip）
    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    float travel = std::fabs(m_moveDir.x) * size.x +
                   std::fabs(m_moveDir.y) * size.y +
                   std::fabs(m_moveDir.z) * size.z;
    if (travel < 1.0f) travel = 64.0f;  // 兜底
    travel += m_lip;

    m_closedPos = m_position;
    m_openPos   = m_closedPos + m_moveDir * travel;
    m_state = 0;

    // 创建 kinematic body（dynamic 但 gravity 0，或者 kinematic）
    // 阶段 3 简化：用 CreateBox + gravity factor 0
    float half[3] = { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f };
    if (half[0] > 0.1f && half[1] > 0.1f && half[2] > 0.1f) {
        float center[3] = { m_position.x, m_position.y, m_position.z };
        uint32_t body = m_ctx->physics->CreateBox(half, center, 50.0f, 0, this);
        if (body) {
            world.RegisterBody(body, this);
            m_ctx->physics->SetBodyGravityFactor(body, 0.0f);
        }
    }
}

void func_door::Think(World& world, float dt) {
    if (m_state == 1) {  // opening
        glm::vec3 toOpen = m_openPos - m_position;
        float dist = glm::length(toOpen);
        float step = m_speed * dt;
        if (dist <= step || dist < 0.1f) {
            m_position = m_openPos;
            m_state = 2;
            m_openTimer = m_wait;
            FireOutput(world, "OnFullyOpen", nullptr);
            if (HasBody()) m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y, m_position.z);
        } else {
            m_position += glm::normalize(toOpen) * step;
            if (HasBody()) m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y, m_position.z);
        }
    } else if (m_state == 2 && m_wait >= 0.0f) {
        m_openTimer -= dt;
        if (m_openTimer <= 0.0f) {
            m_state = 3;
        }
    } else if (m_state == 3) {  // closing
        glm::vec3 toClosed = m_closedPos - m_position;
        float dist = glm::length(toClosed);
        float step = m_speed * dt;
        if (dist <= step || dist < 0.1f) {
            m_position = m_closedPos;
            m_state = 0;
            FireOutput(world, "OnFullyClosed", nullptr);
            if (HasBody()) m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y, m_position.z);
        } else {
            m_position += glm::normalize(toClosed) * step;
            if (HasBody()) m_ctx->physics->SetBodyPosition(m_bodyId, m_position.x, m_position.y, m_position.z);
        }
    }
}

void func_door::AcceptInput(World& world, const std::string& inputName,
                            Entity* activator, const std::string& param) {
    if (inputName == "Open") {
        if (m_locked || m_state == 1 || m_state == 2) return;
        m_state = 1;
        FireOutput(world, "OnOpen", activator);
        return;
    }
    if (inputName == "Close") {
        if (m_locked || m_state == 0 || m_state == 3) return;
        m_state = 3;
        FireOutput(world, "OnClose", activator);
        return;
    }
    if (inputName == "Toggle") {
        if (m_state == 0 || m_state == 3) AcceptInput(world, "Open", activator, param);
        else AcceptInput(world, "Close", activator, param);
        return;
    }
    if (inputName == "Lock")   { m_locked = true;  return; }
    if (inputName == "Unlock") { m_locked = false; return; }
    if (inputName == "SetSpeed") {
        m_speed = std::atof(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}