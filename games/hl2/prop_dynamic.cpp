#include "prop_dynamic.h"
#include "World.h"
#include "EngineContext.h"
#include "IPhysics.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <sstream>

void prop_dynamic::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    m_modelName = data.GetString("model", "");
    if (!m_modelName.empty()) {
        // 统一小写、反斜杠转正斜杠（和 ClientGame 里 modelName 处理一致）
        for (char& c : m_modelName) {
            if (c == '\\') c = '/';
            else c = (char)std::tolower((unsigned char)c);
        }
    }

    m_defaultAnim = data.GetString("DefaultAnim", "");
    m_currentAnim = m_defaultAnim;

    int sf = data.GetInt("spawnflags", 0);
    m_useAnim      = (sf & 1) == 0 ? true : true;  // 1 通常是 "Start with animation"，先统一 true
    m_worldSpace   = (sf & 2) != 0;
    m_noCollision  = (sf & 8) != 0;

    m_playbackRate = 1.0f;
    m_animState    = 0;
    m_animPlaying  = !m_currentAnim.empty();

    // 尺寸：优先 bbox，其次默认
    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    if (size.x > 0.01f || size.y > 0.01f || size.z > 0.01f) {
        m_halfExtents = glm::vec3(
            std::max(0.5f, std::fabs(size.x) * 0.5f),
            std::max(0.5f, std::fabs(size.y) * 0.5f),
            std::max(0.5f, std::fabs(size.z) * 0.5f));
        // 如果 bbox 是相对 origin 的，把位置挪到中心
        m_position += (m_bboxMaxs + m_bboxMins) * 0.5f;
    }

    // prop_dynamic 默认没有物理体（kinematic 视觉体）；不需要 CreateBox。
    // 如果需要挡子弹/被击，可以按需 CreateTrapBody，这里先不做。
}

void prop_dynamic::Think(World& world, float dt) {
    // 阶段 3：无每帧动作；动画状态由输入改，渲染侧后续读 GetAnimState()
    // 若后续需要循环播放/关键帧推进，在这里累加 m_animTime
}

void prop_dynamic::Destroy(World& world) {
    Entity::Destroy(world);
}

void prop_dynamic::AcceptInput(World& world, const std::string& inputName,
                               Entity* activator, const std::string& param) {
    if (inputName == "SetAnimation") {
        m_currentAnim = param;
        m_animPlaying = !param.empty();
        m_animState = param.empty() ? 0 : 1;   // 简单状态：非空=播放
        return;
    }
    if (inputName == "SetDefaultAnimation") {
        m_defaultAnim = param;
        return;
    }
    if (inputName == "SetAnimationNoReset") {
        m_currentAnim = param;
        m_animPlaying = !param.empty();
        m_animState = param.empty() ? 0 : 1;
        return;
    }
    if (inputName == "SetPlaybackRate") {
        m_playbackRate = (float)std::atof(param.c_str());
        if (m_playbackRate <= 0.0f) m_playbackRate = 1.0f;
        return;
    }
    if (inputName == "SetModel") {
        if (!param.empty()) {
            m_modelName = param;
            for (char& c : m_modelName) {
                if (c == '\\') c = '/';
                else c = (char)std::tolower((unsigned char)c);
            }
        }
        return;
    }
    if (inputName == "FadeAndKill") {
        MarkForKill();
        return;
    }
    // SetParent / ClearParent / Enable / Disable / Toggle / Kill / FireUser* 走基类
    Entity::AcceptInput(world, inputName, activator, param);
}