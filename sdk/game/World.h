#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

#include "Entity.h"          // 含 MapData.h / nlohmann
#include "MapData.h"
#include "PlayerState.h"
#include "Weapon.h"
#include "WeaponSystem.h"

#include "RetroAPI.h"

struct EngineContext;
class  EntityFactory;

struct DelayedIOEvent {
    std::string targetname;
    std::string inputName;
    std::string param;
    float    timeRemaining = 0.0f;
    uint32_t activatorId   = 0;
    // ---- 新 ----
    int      linkIndex      = -1;
    uint32_t sourceEntityId = 0;    
};

struct WorldRaycastHit {
    bool      hit      = false;
    float     distance = 0.0f;
    float     fraction = 1.0f;
    glm::vec3 hitPos{0.0f};
    glm::vec3 hitNormal{0.0f};
    uint32_t  bodyId   = 0;     // 0 = 无效
    Entity*   entity   = nullptr;
};

// 通用的实体快照数据（绝对不包含任何具体的游戏业务）
struct EntityRenderData {
    float center[3];
    float halfExtents[3];
    uint32_t classId;   // 0=通用道具, 1=NPC, 2=玩家, 等等（只传数字 ID）
    float yaw;
    int entityType;
    int animState;     // 👈 确保有
    char animName[64];    // 新增
    char modelName[256]; // 👈 加上这个
};

class World {

public:
    struct DynamicLightData {
        float pos[3]      = {};
        float color[3]    = {1.0f, 1.0f, 1.0f};
        float radius      = 200.0f;
        float intensity   = 1.0f;
        float dir[3]      = {0.0f, -1.0f, 0.0f};
        float innerCos    = -2.0f;
        float outerCos    = -2.0f;
    };

    RETRO_API World() = default;
    RETRO_API ~World() { Clear(); }
    RETRO_API void Init(EngineContext* ctx);
    RETRO_API void LoadFromMap(const MapData& mapData);
    RETRO_API void Update(float dt);
    RETRO_API void Clear();
    RETRO_API void UpdatePlayer(float dt);    // 原 Player.cpp 的 sweep 逻辑
    // Physics body <-> Entity（uint32_t，0=无效）
    RETRO_API void RegisterBody(uint32_t bodyId, Entity* entity);
    RETRO_API void UnregisterBody(uint32_t bodyId);
    RETRO_API Entity* GetEntityFromBody(uint32_t bodyId) const;
    RETRO_API void RadiusDamage(const glm::vec3& center, float radius, float maxDamage,
                      float maxForce, Entity* attacker = nullptr);
    RETRO_API void GetRenderEntities(std::vector<EntityRenderData>& out) const;
    RETRO_API Entity* SpawnEntityFromRecord(const MapData::EntityKV& rec);
    RETRO_API uint32_t CollectDynamicLights(DynamicLightData* outLights, uint32_t maxLights,
                                            const glm::vec3& referencePos) const;

    // Entity management
    template <typename T, typename... Args>
    T* SpawnEntity(Args&&... args) {
        auto ent = std::make_unique<T>(std::forward<Args>(args)...);
        T* rawPtr = ent.get();
        ent->m_id  = m_nextEntityId++;
        ent->m_ctx = m_ctx;
        m_entities.push_back(std::move(ent));
        m_idLookup[rawPtr->m_id] = rawPtr;
        return rawPtr;
    }

    Entity* GetEntityById(uint32_t id) const;
    std::vector<Entity*> FindEntitiesByName(const std::string& targetname) const;
    std::vector<Entity*> FindEntitiesByClass(const std::string& classname) const;
    const std::vector<std::unique_ptr<Entity>>& GetEntities() const { return m_entities; }

    // Gameplay helpers
    // 三参数：内部硬编码忽略 m_playerBodyId
    WorldRaycastHit Raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const;

    // Player & NavGraph
    void      SetPlayerState(const glm::vec3& pos, float hp);
    glm::vec3 GetPlayerPosition() const { return m_player.pos; }
    float     GetPlayerHealth() const { return m_playerHealth; }
    const std::vector<MapData::NodeData>& GetFilteredNavNodes() const { return m_filteredNavNodes; }

    void SetPlayerState(PlayerState* ps) { m_playerState = ps; }
    PlayerState* GetPlayerState() const  { return m_playerState; }

    void  DamagePlayer(float dmg) { m_pendingPlayerDamage += dmg; }
    float ConsumePlayerDamage() {
        float d = m_pendingPlayerDamage;
        m_pendingPlayerDamage = 0.0f;
        return d;
    }

    void SetMapData(const MapData* map) { m_mapData = map; }
    const MapData* GetMapData() const { return m_mapData; }

    void QueueEvent(const std::string& targetname, const std::string& inputName,
                    const std::string& param, float delay, Entity* activator = nullptr,
                    int linkIndex = -1, uint32_t sourceEntityId = 0);

    void RequestLevelChange(const std::string& nextMapName) { m_pendingLevelChange = nextMapName; }
    bool HasPendingLevelChange() const { return !m_pendingLevelChange.empty(); }
    std::string ConsumePendingLevelChange() {
        std::string next = m_pendingLevelChange;
        m_pendingLevelChange.clear();
        return next;
    }

    glm::vec3 GetPlayerStartPos() const { return m_playerStartPos; }
    glm::vec3 GetPlayerStartAngles() const { return m_playerStartAngles; }

    // Player body id（uint32_t），Raycast 内部忽略
    void     SetPlayerBodyId(uint32_t id) { m_playerBodyId = id; }
    uint32_t GetPlayerBodyId() const { return m_playerBodyId; }

    // Player / Weapon 状态（B 方案：launcher 不碰，hl2game 通过 World 驱动）
    PlayerState&       GetPlayer()       { return m_player; }
    const PlayerState& GetPlayer() const { return m_player; }
    WeaponState&       GetWeaponState()       { return m_weaponState; }
    const WeaponState& GetWeaponState() const { return m_weaponState; }
    WeaponSystem&      GetWeaponSystem() { return m_weaponSystem; }

    WorldRaycastHit RaycastWithIgnore(const glm::vec3& origin, const glm::vec3& dir,
                                    float maxDist, uint32_t ignoreBodyId) const;    

    // ---- Logic Graph runtime ----
    void FireLogicEvent(const std::string& sourceName, const std::string& eventName,
                        Entity* activator = nullptr, const std::string& overrideParam = "");
    const std::vector<MapData::LogicNode>& GetLogicNodes() const { return m_logicNodes; }

    // ---- 新：I/O 运行时 ----
    struct LogicLinkRuntime {
        int remainingFires = -1;   // -1 无限，0 用完，>0 剩余
    };
    std::vector<LogicLinkRuntime> m_linkRuntime;
    float m_time = 0.0f;

    void FireLogicEventFrom(Entity* source, const std::string& eventName,
                            Entity* activator = nullptr,
                            const std::string& overrideParam = "");

    std::vector<Entity*> ResolveTargets(const std::string& target,
                                        Entity* activator, Entity* self) const;

    void AddOutput(Entity& source, const std::string& param); // 阶段 5 占位
    void CancelPendingEvents(Entity* source);
    void KillHierarchy(Entity* root);

    Entity* GetPlayerEntity() const { return m_playerEntity; }
    void SetPlayerEntity(Entity* ent) { m_playerEntity = ent; }

    void SetSkyName(const std::string& name) { m_skyName = name; }
    const std::string& GetSkyName() const { return m_skyName; }

    static bool s_ioDebug;    
private:
    void ProcessIOEvents(float dt);
    void SweepDestroyedEntities();

    float RaycastDist(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const;

    void FireLogicEventImpl(const std::string& sourceName, uint32_t sourceEntityId,
                            const std::string& eventName, Entity* activator,
                            const std::string& overrideParam);

    EngineContext* m_ctx = nullptr;

    uint32_t m_nextEntityId = 1;
    std::vector<std::unique_ptr<Entity>> m_entities;
    std::unordered_map<uint32_t, Entity*> m_idLookup;
    std::unordered_map<uint32_t, Entity*> m_bodyLookup;
    std::vector<DelayedIOEvent> m_ioQueue;
    std::string m_pendingLevelChange;

    glm::vec3 m_playerPos{0.0f};
    float     m_playerHealth = 100.0f;
    float     m_pendingPlayerDamage = 0.0f;
    const MapData* m_mapData = nullptr;

    std::vector<MapData::NodeData> m_filteredNavNodes;

    glm::vec3 m_playerStartPos{0.0f};
    glm::vec3 m_playerStartAngles{0.0f};
    bool      m_hasPlayerStart = false;

    uint32_t m_playerBodyId = 0;

    PlayerState  m_player;
    WeaponState  m_weaponState;
    WeaponSystem m_weaponSystem;

    std::vector<MapData::LogicNode> m_logicNodes;

    Entity* m_playerEntity = nullptr;

    PlayerState* m_playerState;

    std::string m_skyName;
};

extern "C" RETRO_API World* CreateWorld();
extern "C" RETRO_API void DestroyWorld(World* world);