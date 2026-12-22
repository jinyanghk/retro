#pragma once
#include "Entity.h"
#include <string>

class prop_dynamic : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void Destroy(World& world) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    // 渲染
    std::string GetRenderModel() const override {
        if (m_modelName.size() > 4 && m_modelName.substr(m_modelName.size() - 4) == ".mdl") {
            return m_modelName.substr(0, m_modelName.size() - 4) + ".gltf";
        }
        return m_modelName;
    }
    
    void GetRenderHalfExtents(float out[3]) const override {
        out[0] = m_halfExtents.x;
        out[1] = m_halfExtents.y;
        out[2] = m_halfExtents.z;
    }
    int GetRenderEntityType() const override { return 4; }  // 4 = prop_dynamic（按你现有类型编号调）
    int GetAnimState() const override { return m_animState; }

    // I/O 状态查询
    const std::string& GetCurrentAnim() const { return m_currentAnim; }
    const std::string& GetDefaultAnim() const { return m_defaultAnim; }
    bool IsAnimationPlaying() const { return m_animPlaying; }

private:
    std::string m_modelName;
    std::string m_currentAnim;
    std::string m_defaultAnim;
    glm::vec3   m_halfExtents{16.0f, 32.0f, 16.0f};

    int   m_animState = 0;
    bool  m_animPlaying = false;
    float m_playbackRate = 1.0f;
    bool  m_useAnim = true;          // spawnflags & 1
    bool  m_worldSpace = true;       // spawnflags & 2 等
    bool  m_noCollision = false;     // spawnflags & 8 之类
};