#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include "MapData.h"   // EntitySpawnData::record = const MapData::EntityKV*
#include "RetroAPI.h"

class World;
struct EngineContext;


struct EntitySpawnData {
    const MapData::EntityKV* record = nullptr;
    nlohmann::json properties = nlohmann::json::object();

    std::string GetString(const std::string& key, const std::string& def = "") const;
    float       GetFloat (const std::string& key, float def = 0.0f) const;
    int         GetInt   (const std::string& key, int def = 0) const;
    glm::vec3   GetVec3  (const std::string& key, const glm::vec3& def = glm::vec3(0.0f)) const;
};

class RETRO_API Entity {
public:
    virtual ~Entity() = default;

    // Lifecycle
    virtual void Spawn(World& world, const EntitySpawnData& data);
    virtual void Think(World& world, float dt) {}
    virtual void Destroy(World& world);

    // Interactions
    virtual void Use(World& world, Entity* activator) {}
    virtual void Touch(World& world, Entity* other) {}
    virtual void TakeDamage(World& world, float amount, Entity* attacker,
                            const glm::vec3& force = glm::vec3(0.0f));

    // Source-style I/O
    void FireOutput(World& world, const std::string& outputName,
                    Entity* activator = nullptr, const std::string& overrideParam = "");
    virtual void AcceptInput(World& world, const std::string& inputName,
                             Entity* activator, const std::string& param);

    // Identity
    uint32_t GetId() const { return m_id; }
    const std::string& GetClassname() const { return m_classname; }
    const std::string& GetTargetname() const { return m_targetname; }

    glm::vec3 GetPosition() const { return m_position; }
    void SetPosition(const glm::vec3& pos) { m_position = pos; }
    glm::vec3 GetAngles() const { return m_angles; }
    void SetAngles(const glm::vec3& angles) { m_angles = angles; }
    glm::vec3 GetBBoxMins() const { return m_bboxMins; }
    glm::vec3 GetBBoxMaxs() const { return m_bboxMaxs; }

    // Physics link —— uint32_t，0 = 无效
    uint32_t GetBodyId() const { return m_bodyId; }
    bool HasBody() const { return m_bodyId != 0; }

    // Health
    float GetHealth() const { return m_health; }
    void  SetHealth(float hp) { m_health = hp; }
    bool  IsAlive() const { return m_health > 0.0f; }

    void MarkForKill() { m_pendingKill = true; }
    bool IsPendingKill() const { return m_pendingKill; }

    virtual bool CanBePickedUp() const { return false; }
    virtual std::string GetRenderModel() const { return ""; }
    
    virtual int GetRenderState() const { return 0; }

    virtual int GetRenderEntityType() const { return 0; }
    virtual int GetAnimState() const { return 0; }    
    virtual const char* GetAnimName() const { return ""; }   // 新增

    // 实体的半尺寸，默认 16
    virtual void GetRenderHalfExtents(float out[3]) const {
        out[0] = out[1] = out[2] = 16.0f;
    }
    // 渲染中心 = m_position
    glm::vec3 GetRenderCenter() const { return m_position; }
    // 渲染脚底 = center - halfExtents.y
    glm::vec3 GetRenderFeet() const {
        float he[3]; GetRenderHalfExtents(he);
        return m_position - glm::vec3(0.0f, he[1], 0.0f);
    }

    virtual glm::vec3 GetRenderModelOriginOffset() const {
        float he[3]; GetRenderHalfExtents(he);
        return glm::vec3(0.0f, -he[1], 0.0f);
    }    

    // 新：逻辑通用状态
    bool m_enabled = true;

    // 新：logic_auto 等需要的地图加载回调
    virtual void OnMapSpawn(World& world) {}

    uint32_t m_parentId = 0;
    glm::vec3 m_parentOffset{0.0f};      // Parent-local position offset
    glm::vec3 m_parentAngleOffset{0.0f}; // Parent-local angle delta (degrees)
    uint32_t GetParentId() const { return m_parentId; }

    virtual bool IsDynamicLight(float outPos[3], float outColor[3],
                                float& outRadius, float& outIntensity) const { return false; }
    virtual bool IsDynamicLightSpot(float outPos[3], float outColor[3],
                                    float& outRadius, float& outIntensity,
                                    float outDir[3], float& outInnerCos,
                                    float& outOuterCos) const {
        outDir[0] = 0.0f; outDir[1] = -1.0f; outDir[2] = 0.0f;
        outInnerCos = -2.0f;
        outOuterCos = -2.0f;
        return IsDynamicLight(outPos, outColor, outRadius, outIntensity);
    }
protected:
    friend class World;

    // World 注入，实体内部通过 m_ctx->physics / m_ctx->audio 调下层
    EngineContext* m_ctx = nullptr;

    uint32_t m_id = 0;
    std::string m_classname;
    std::string m_targetname;

    glm::vec3 m_position{0.0f};
    glm::vec3 m_angles{0.0f};
    glm::vec3 m_bboxMins{0.0f};
    glm::vec3 m_bboxMaxs{0.0f};

    uint32_t m_bodyId = 0;   // 0 = 无物理体
    float    m_health = 0.0f;
    bool     m_pendingKill = false;

};