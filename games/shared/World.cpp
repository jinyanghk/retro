#include "World.h"                 // sdk/game/
#include "EntityFactory.h"         // sdk/game/
#include "EngineContext.h"         // sdk/public/
#include "IPhysics.h"              // sdk/public/
#include "IRenderer.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <cstdlib>
#include <nlohmann/json.hpp>

bool World::s_ioDebug = false;

// ============================================================================
// Lifecycle
// ============================================================================

void World::Init(EngineContext* ctx) {
    m_ctx = ctx;
    // 👇 因为 World 在 libbase 里，它能直接访问 EntityFactory
    if (m_ctx && !m_ctx->entityFactory) {
        static EntityFactory s_factory; // 👈 放在 libbase 的静态区，全进程唯一
        m_ctx->entityFactory = (void*)&s_factory;
    }
}

void World::Clear() {
    for (auto& ent : m_entities) {
        if (ent) ent->Destroy(*this);
    }
    m_entities.clear();
    m_idLookup.clear();
    m_bodyLookup.clear();
    m_ioQueue.clear();
    m_pendingLevelChange.clear();
    m_nextEntityId = 1;
    // ---- 新 ----
    m_linkRuntime.clear();
    m_time = 0.0f;
}

void World::LoadFromMap(const MapData& mapData) {
    Clear();
    m_mapData = &mapData;
    m_logicNodes = mapData.logicNodes;

    // 新：初始化 runtime（repeat 计数）
    m_linkRuntime.clear();
    m_linkRuntime.resize(m_logicNodes.size());
    for (size_t i = 0; i < m_logicNodes.size(); ++i) {
        m_linkRuntime[i].remainingFires = m_logicNodes[i].repeatCount;
    }
    m_time = 0.0f;

    printf("[World] Total entities in mapData: %zu\n", mapData.entities.size());

    int spawnedCount = 0;
    for (const auto& rec : mapData.entities) {
        std::string cls = rec.classname;

        // 1. info_player_start：只记录坐标，不生成实体
        if (cls == "info_player_start") {
            bool isPrimary = false;
            if (rec.kv.contains("properties") && rec.kv["properties"].is_object()
                && rec.kv["properties"].contains("spawnflags")) {
                auto& f = rec.kv["properties"]["spawnflags"];
                if (f.is_string())              isPrimary = (f.get<std::string>() == "1");
                else if (f.is_number_integer()) isPrimary = (f.get<int>() == 1);
            } else if (rec.kv.contains("spawnflags")) {
                auto& f = rec.kv["spawnflags"];
                if (f.is_string())              isPrimary = (f.get<std::string>() == "1");
                else if (f.is_number_integer()) isPrimary = (f.get<int>() == 1);
            }
            if (!m_hasPlayerStart || isPrimary) {
                m_playerStartPos    = rec.origin;
                m_playerStartAngles = rec.angles;
                m_hasPlayerStart    = true;
                printf("[World] Player start at (%.1f, %.1f, %.1f), primary=%d\n",
                       m_playerStartPos.x, m_playerStartPos.y, m_playerStartPos.z,
                       isPrimary ? 1 : 0);
            }
            continue;
        }

        // 2. 纯逻辑实体：跳过

        auto ent = static_cast<EntityFactory*>(m_ctx->entityFactory)->Create(rec.classname);
        if (!ent) continue;

        EntitySpawnData spawnData;
        spawnData.record = &rec;
        if (rec.kv.is_object()) {
            if (rec.kv.contains("properties") && rec.kv["properties"].is_object())
                spawnData.properties = rec.kv["properties"];
            else
                spawnData.properties = rec.kv;
        }

        Entity* rawPtr   = ent.get();
        rawPtr->m_id     = m_nextEntityId++;
        rawPtr->m_ctx    = m_ctx;                  // ← 注入 EngineContext
        m_idLookup[rawPtr->m_id] = rawPtr;
        m_entities.push_back(std::move(ent));

        rawPtr->Spawn(*this, spawnData);
        ++spawnedCount;
    }

    printf("[World] Spawned %d entities.\n", spawnedCount);

    // 3. 导航节点过滤（用 IPhysics::TraceStaticMesh 替代 BVH::TraceBVH）
    std::vector<MapData::NodeData> validNodes;
    std::vector<uint32_t> remap(mapData.navNodes.size(), (uint32_t)-1);
    std::vector<MapData::NodeData> tempNodes = mapData.navNodes;

    for (size_t i = 0; i < tempNodes.size(); ++i) {
        const auto& node = tempNodes[i];
        float normal[3] = {};
        float dist = 0.0f;

        // 向下探地面
        float o[3] = { node.pos.x, node.pos.y + 64.0f, node.pos.z };
        float d[3] = { 0.0f, -1.0f, 0.0f };
        if (!m_ctx->physics->TraceStaticMesh(o, d, 144.0f, normal, &dist)) continue;

        // 4 向探墙
        glm::vec3 dirs[4] = { {1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1} };
        int blocked = 0;
        for (auto& dir : dirs) {
            float wo[3] = { node.pos.x, node.pos.y + 32.0f, node.pos.z };
            float wd[3] = { dir.x, dir.y, dir.z };
            float wn[3] = {};
            float wdist = 0.0f;
            if (m_ctx->physics->TraceStaticMesh(wo, wd, 32.0f, wn, &wdist) && wdist < 16.0f)
                ++blocked;
        }
        if (blocked >= 3) continue;

        remap[i] = (uint32_t)validNodes.size();
        validNodes.push_back(node);
    }

    // 剔除穿墙连线
    for (auto& node : validNodes) {
        std::vector<uint32_t> newLinks;
        for (auto oldLink : node.links) {
            if (oldLink >= remap.size() || remap[oldLink] == (uint32_t)-1) continue;
            glm::vec3 target = tempNodes[oldLink].pos;
            glm::vec3 dir    = target - node.pos;
            float dist = glm::length(dir);
            if (dist < 0.1f) continue;
            dir /= dist;

            float o[3] = { node.pos.x, node.pos.y + 32.0f, node.pos.z };
            float d[3] = { dir.x, dir.y, dir.z };
            float n[3] = {}; float hd = 0.0f;
            if (!m_ctx->physics->TraceStaticMesh(o, d, dist, n, &hd) || hd > dist - 10.0f)
                newLinks.push_back(remap[oldLink]);
        }
        node.links = std::move(newLinks);
    }

    m_filteredNavNodes = std::move(validNodes);


    // 阶段 3: logic_auto 的 OnMapSpawn
    for (size_t i = 0; i < m_entities.size(); ++i) {
        Entity* e = m_entities[i].get();
        if (e && !e->IsPendingKill() && e->GetClassname() == "logic_auto")
            e->OnMapSpawn(*this);
    }
    SweepDestroyedEntities();   // m_removeOnFire 的 logic_auto 会被清掉

}

// ============================================================================
// Update
// ============================================================================

void World::Update(float dt) {
    m_time += dt;
    // 父跟随
    for (auto& e : m_entities) {
        if (e->m_parentId != 0) {
            if (Entity* p = GetEntityById(e->m_parentId)) {
                e->m_position = p->GetPosition() + e->m_parentOffset;
                if (e->HasBody() && m_ctx && m_ctx->physics)
                    m_ctx->physics->SetBodyPosition(e->m_bodyId,
                        e->m_position.x, e->m_position.y, e->m_position.z);
            }
        }
    }
    ProcessIOEvents(dt);

    size_t count = m_entities.size();
    for (size_t i = 0; i < count; ++i) {
        Entity* ent = m_entities[i].get();
        if (ent && !ent->IsPendingKill())
            ent->Think(*this, dt);
    }
    SweepDestroyedEntities();
}

void World::UpdatePlayer(float dt) {
    PlayerState& p = m_player;
    p.vel.y -= 800.0f * dt;

    // 垂直
    float dy = p.vel.y * dt;
    if (dy <= 0.0f) {
        float check = -dy + p.halfHeight + 2.0f;
        float d = RaycastDist(p.pos, glm::vec3(0,-1,0), check);
        if (d < check) {
            p.pos.y -= (d - p.halfHeight);
            p.vel.y = 0.0f;
            p.isGrounded = true;
        } else {
            p.pos.y += dy;
            p.isGrounded = false;
        }
    } else {
        float check = dy + p.halfHeight;
        float d = RaycastDist(p.pos, glm::vec3(0,1,0), check);
        if (d < check) {
            p.pos.y += std::max(0.0f, d - p.halfHeight);
            p.vel.y = 0.0f;
        } else {
            p.pos.y += dy;
        }
        p.isGrounded = false;
    }

    // X
    float dx = p.vel.x * dt;
    if (std::abs(dx) > 0.0001f) {
        glm::vec3 dirX(dx > 0 ? 1.0f : -1.0f, 0, 0);
        float check = std::abs(dx) + p.radius;
        float d = RaycastDist(p.pos, dirX, check);
        if (d < check) {
            p.pos.x += dirX.x * std::max(0.0f, d - p.radius);
            p.vel.x = 0.0f;
        } else p.pos.x += dx;
    }

    // Z
    float dz = p.vel.z * dt;
    if (std::abs(dz) > 0.0001f) {
        glm::vec3 dirZ(0, 0, dz > 0 ? 1.0f : -1.0f);
        float check = std::abs(dz) + p.radius;
        float d = RaycastDist(p.pos, dirZ, check);
        if (d < check) {
            p.pos.z += dirZ.z * std::max(0.0f, d - p.radius);
            p.vel.z = 0.0f;
        } else p.pos.z += dz;
    }

    // 同步玩家 kinematic body
    if (m_playerBodyId != 0 && m_ctx && m_ctx->physics)
        m_ctx->physics->SetBodyPosition(m_playerBodyId, p.pos.x, p.pos.y, p.pos.z);
}

float World::RaycastDist(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const {
    if (!m_ctx || !m_ctx->physics) return maxDist;
    float o[3] = { origin.x, origin.y, origin.z };
    float d[3] = { dir.x, dir.y, dir.z };
    RaycastResult rr;
    if (m_ctx->physics->Raycast(o, d, maxDist, 0x3, m_playerBodyId, &rr) && rr.hit)
        return rr.distance;
    return maxDist;
}

// ============================================================================
// IO / sweep
// ============================================================================

void World::ProcessIOEvents(float dt) {
    for (size_t i = 0; i < m_ioQueue.size(); ) {
        m_ioQueue[i].timeRemaining -= dt;
        if (m_ioQueue[i].timeRemaining <= 0.0f) {
            DelayedIOEvent ev = std::move(m_ioQueue[i]);
            m_ioQueue.erase(m_ioQueue.begin() + i);

            Entity* activator = GetEntityById(ev.activatorId);
            Entity* source    = GetEntityById(ev.sourceEntityId);
            auto targets = ResolveTargets(ev.targetname, activator, source);
            for (Entity* target : targets) {
                if (target && !target->IsPendingKill())
                    target->AcceptInput(*this, ev.inputName, activator, ev.param);
            }
        } else ++i;
    }
}

void World::SweepDestroyedEntities() {
    for (size_t i = 0; i < m_entities.size(); ) {
        if (m_entities[i]->IsPendingKill()) {
            Entity* ent = m_entities[i].get();
            ent->Destroy(*this);
            m_idLookup.erase(ent->GetId());
            m_entities.erase(m_entities.begin() + i);
        } else ++i;
    }
}

// ============================================================================
// Lookup
// ============================================================================

Entity* World::GetEntityById(uint32_t id) const {
    auto it = m_idLookup.find(id);
    return it != m_idLookup.end() ? it->second : nullptr;
}

std::vector<Entity*> World::FindEntitiesByName(const std::string& targetname) const {
    std::vector<Entity*> out;
    if (targetname.empty()) return out;
    for (const auto& e : m_entities)
        if (!e->IsPendingKill() && e->GetTargetname() == targetname)
            out.push_back(e.get());
    return out;
}

std::vector<Entity*> World::ResolveTargets(const std::string& target,
                                           Entity* activator, Entity* self) const {
    std::vector<Entity*> out;
    if (target.empty()) return out;

    if (target == "!activator" || target == "!caller") {
        if (activator) out.push_back(activator);
        return out;
    }
    if (target == "!self") {
        if (self) out.push_back(self);
        return out;
    }
    if (target == "!player") {
        // 玩家目前不是 Entity（PlayerState），先返回空
        return out;
    }
    if (target[0] == '*') {
        int id = atoi(target.c_str() + 1);
        if (id > 0) {
            if (Entity* e = GetEntityById((uint32_t)id)) out.push_back(e);
        }
        return out;
    }
    if (!target.empty() && target.back() == '*') {
        std::string prefix = target.substr(0, target.size() - 1);
        for (const auto& e : m_entities) {
            if (e->IsPendingKill()) continue;
            const std::string& tn = e->GetTargetname();
            if (tn.size() >= prefix.size() && tn.compare(0, prefix.size(), prefix) == 0)
                out.push_back(e.get());
        }
        return out;
    }
    return FindEntitiesByName(target);
}

std::vector<Entity*> World::FindEntitiesByClass(const std::string& classname) const {
    std::vector<Entity*> out;
    for (const auto& e : m_entities)
        if (!e->IsPendingKill() && e->GetClassname() == classname)
            out.push_back(e.get());
    return out;
}

// ============================================================================
// Body <-> Entity
// ============================================================================

void World::RegisterBody(uint32_t bodyId, Entity* entity) {
    if (bodyId == 0 || !entity) return;
    entity->m_bodyId = bodyId;
    m_bodyLookup[bodyId] = entity;
}

void World::UnregisterBody(uint32_t bodyId) {
    if (bodyId == 0) return;
    m_bodyLookup.erase(bodyId);
}

Entity* World::GetEntityFromBody(uint32_t bodyId) const {
    if (bodyId == 0) return nullptr;
    auto it = m_bodyLookup.find(bodyId);
    return it != m_bodyLookup.end() ? it->second : nullptr;
}

// ============================================================================
// Raycast
// ============================================================================

WorldRaycastHit World::Raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const {
    return RaycastWithIgnore(origin, dir, maxDist, m_playerBodyId);
}

WorldRaycastHit World::RaycastWithIgnore(const glm::vec3& origin, const glm::vec3& dir,
                                         float maxDist, uint32_t ignoreBodyId) const {
    WorldRaycastHit out;
    out.distance = maxDist;
    if (!m_ctx || !m_ctx->physics) return out;

    float o[3] = { origin.x, origin.y, origin.z };
    float d[3] = { dir.x, dir.y, dir.z };
    RaycastResult rr;
    if (m_ctx->physics->Raycast(o, d, maxDist, 0x3, ignoreBodyId, &rr) && rr.hit) {
        out.hit       = true;
        out.distance  = rr.distance;
        out.fraction  = (maxDist > 0.0f) ? (rr.distance / maxDist) : 0.0f;
        out.hitPos    = glm::vec3(rr.point[0], rr.point[1], rr.point[2]);
        out.hitNormal = glm::vec3(rr.normal[0], rr.normal[1], rr.normal[2]);
        out.bodyId    = rr.bodyId;
        out.entity    = GetEntityFromBody(rr.bodyId);
    }
    return out;
}

// ============================================================================
// Misc
// ============================================================================

void World::RadiusDamage(const glm::vec3& center, float radius, float maxDamage, float maxForce, Entity* attacker) {
    if (radius <= 0.0f) return;
    for (size_t i = 0; i < m_entities.size(); ++i) {
        Entity* ent = m_entities[i].get();
        if (!ent || ent->IsPendingKill() || ent == attacker) continue;
        glm::vec3 diff = ent->GetPosition() - center;
        float dist = glm::length(diff);
        if (dist <= radius) {
            float falloff = 1.0f - dist / radius;
            glm::vec3 dir = (dist > 0.001f) ? diff / dist : glm::vec3(0,1,0);
            ent->TakeDamage(*this, maxDamage * falloff, attacker, dir * (maxForce * falloff));
        }
    }
}

void World::QueueEvent(const std::string& targetname, const std::string& inputName,
                       const std::string& param, float delay, Entity* activator,
                       int linkIndex, uint32_t sourceEntityId) {
    DelayedIOEvent ev;
    ev.targetname    = targetname;
    ev.inputName     = inputName;
    ev.param         = param;
    ev.timeRemaining = std::max(0.0f, delay);
    ev.activatorId   = activator ? activator->GetId() : 0;
    ev.linkIndex     = linkIndex;
    ev.sourceEntityId = sourceEntityId;
    m_ioQueue.push_back(std::move(ev));
}

// World.cpp
void World::AddOutput(Entity& source, const std::string& param) {
    // 格式: "<output> <target>:<input>:<param>:<delay>:<repeat>"
    std::istringstream iss(param);
    std::string outputName, rest;
    if (!(iss >> outputName >> rest)) {
        printf("[World] AddOutput: bad format '%s'\n", param.c_str());
        return;
    }

    // rest 用 ':' 分 5 段
    std::vector<std::string> parts;
    size_t start = 0;
    for (int i = 0; i < 4; ++i) {
        size_t colon = rest.find(':', start);
        if (colon == std::string::npos) break;
        parts.push_back(rest.substr(start, colon - start));
        start = colon + 1;
    }
    parts.push_back(rest.substr(start));
    if (parts.size() < 5) {
        printf("[World] AddOutput: expected 5 fields, got %zu '%s'\n", parts.size(), param.c_str());
        return;
    }

    MapData::LogicNode node;
    node.sourceName = source.GetTargetname();
    node.eventName  = outputName;
    node.targetName = parts[0];
    node.inputName  = parts[1];
    node.param      = parts[2];
    node.delay      = (float)std::atof(parts[3].c_str());
    node.repeatCount = std::atoi(parts[4].c_str());
    node.nodeType   = 0;

    m_logicNodes.push_back(node);
    m_linkRuntime.push_back({ node.repeatCount });
    printf("[World] AddOutput: %s.%s -> %s.%s param='%s' delay=%.2f repeat=%d\n",
           node.sourceName.c_str(), node.eventName.c_str(),
           node.targetName.c_str(), node.inputName.c_str(),
           node.param.c_str(), node.delay, node.repeatCount);
}

void World::GetRenderEntities(std::vector<EntityRenderData>& out) const {
    out.clear();
    for (const auto& ent : m_entities) {
        if (ent->IsPendingKill()) continue;

        EntityRenderData data{};
        glm::vec3 pos = ent->GetPosition();
        
        data.center[0] = pos.x;
        data.center[1] = pos.y;
        data.center[2] = pos.z;
        ent->GetRenderHalfExtents(data.halfExtents);
        data.entityType = ent->GetRenderEntityType();
        data.animState = ent->GetAnimState();
        strncpy(data.modelName, ent->GetRenderModel().c_str(), 255);
        
        out.push_back(data);
    }
}

World* CreateWorld() { return new World(); }
void DestroyWorld(World* world) { delete world; }

void World::SetPlayerState(const glm::vec3& pos, float hp) {
    m_player.pos = pos;
    m_player.health = hp;
    m_playerPos = pos;   // 保留兼容，或直接删掉 m_playerPos
    m_playerHealth = hp;
}

void World::FireLogicEventImpl(const std::string& sourceName, uint32_t sourceEntityId,
                               const std::string& eventName, Entity* activator,
                               const std::string& overrideParam) {
    if (sourceName.empty() || eventName.empty()) return;

    int fired = 0;
    for (size_t i = 0; i < m_logicNodes.size(); ++i) {
        const auto& node = m_logicNodes[i];
        if (node.nodeType != 0) continue;
        if (node.sourceName != sourceName) continue;
        if (node.eventName  != eventName)  continue;

        // 新：repeat 计数
        if (i < m_linkRuntime.size()) {
            auto& rt = m_linkRuntime[i];
            if (rt.remainingFires == 0) continue;          // 用完
            if (rt.remainingFires > 0) rt.remainingFires--; // 递减
        }

        const std::string& p = overrideParam.empty() ? node.param : overrideParam;
        QueueEvent(node.targetName, node.inputName, p, node.delay, activator,
                   (int)i, sourceEntityId);
        ++fired;
    }
    if (fired > 0 && s_ioDebug) {
        printf("[World] FireLogicEvent source='%s' event='%s' -> %d queued\n",
               sourceName.c_str(), eventName.c_str(), fired);
    }
}

void World::FireLogicEvent(const std::string& sourceName, const std::string& eventName,
                           Entity* activator, const std::string& overrideParam) {
    uint32_t srcId = 0;
    for (const auto& e : m_entities) {
        if (!e->IsPendingKill() && e->GetTargetname() == sourceName) {
            srcId = e->GetId();
            break;
        }
    }
    FireLogicEventImpl(sourceName, srcId, eventName, activator, overrideParam);
}

void World::FireLogicEventFrom(Entity* source, const std::string& eventName,
                               Entity* activator, const std::string& overrideParam) {
    if (!source || eventName.empty()) return;
    FireLogicEventImpl(source->GetTargetname(), source->GetId(),
                       eventName, activator, overrideParam);
}

void World::CancelPendingEvents(Entity* source) {
    if (!source) return;
    uint32_t sid = source->GetId();
    m_ioQueue.erase(
        std::remove_if(m_ioQueue.begin(), m_ioQueue.end(),
            [sid](const DelayedIOEvent& ev) { return ev.sourceEntityId == sid; }),
        m_ioQueue.end());
}

void World::KillHierarchy(Entity* root) {
    if (!root) return;
    uint32_t rootId = root->GetId();
    // 收集 root 和所有 parentId==rootId 的实体（递归）
    std::vector<uint32_t> killList;
    killList.push_back(rootId);
    for (size_t i = 0; i < killList.size(); ++i) {
        uint32_t pid = killList[i];
        for (auto& e : m_entities) {
            if (!e->IsPendingKill() && e->m_parentId == pid)
                killList.push_back(e->GetId());
        }
    }
    for (uint32_t id : killList) {
        if (Entity* e = GetEntityById(id)) e->MarkForKill();
    }
}