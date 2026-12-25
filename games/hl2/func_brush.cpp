// games/hl2/func_brush.cpp
#include "func_brush.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"

void func_brush::Spawn(World& world, const EntitySpawnData& data) {return;
    Entity::Spawn(world, data);
    int sd = data.GetInt("StartDisabled", data.GetInt("startdisabled", 0));
    m_enabled = (sd == 0);
    m_solid = m_enabled;

    if (!m_ctx || !m_ctx->physics) return;

    // Solidity=0 (SOLID_NONE)：Source 里不参与实体碰撞（如 *_clip 裁剪区），
    // 不建实心 AABB 碰撞体，避免把玩家和 NPC 挡死。
    // TODO(阶段6): 精确 *N 几何 + CollisionGroup 支持后，改为只挡 NPC。
    int solidity = data.GetInt("Solidity", 1);
    if (solidity == 0) {
        printf("[func_brush] tn='%s' Solidity=0, skip collision body\n",
               m_targetname.c_str());
        return;
    }

    // AABB 近似：bboxMins/Maxs 相对 origin，center = 相对中心 + m_position
    glm::vec3 center = (m_bboxMins + m_bboxMaxs) * 0.5f + m_position;
    glm::vec3 half   = (m_bboxMaxs - m_bboxMins) * 0.5f;
    if (half.x < 1.0f || half.y < 1.0f || half.z < 1.0f) {
        half = glm::vec3(16.0f);
        center = m_position;
    }

    float h[3] = { half.x, half.y, half.z };
    float c[3] = { center.x, center.y, center.z };
    m_bodyId = m_ctx->physics->CreateStaticBox(h, c, this);

    //printf("[func_brush] tn='%s' center=(%.0f,%.0f,%.0f) half=(%.0f,%.0f,%.0f) body=%u solid=%d\n",
    //       m_targetname.c_str(), center.x, center.y, center.z,
    //       half.x, half.y, half.z, m_bodyId, m_solid ? 1 : 0);

    if (m_bodyId) {
        world.RegisterBody(m_bodyId, this);
        if (!m_solid) {
            m_ctx->physics->SetBodySolid(m_bodyId, false);  // 开局 Disabled
        }
    }
}

void func_brush::ApplySolid(World& world) {
    if (!m_bodyId || !m_ctx || !m_ctx->physics) return;
    if (m_solid == m_enabled) return;  // 无变化
    m_solid = m_enabled;
    m_ctx->physics->SetBodySolid(m_bodyId, m_solid);
}

void func_brush::AcceptInput(World& world, const std::string& inputName,
                             Entity* activator, const std::string& param) {
    Entity::AcceptInput(world, inputName, activator, param);
    // 基类改了 m_enabled，同步到物理
    ApplySolid(world);
}