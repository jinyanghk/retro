#include "npc_maker.h"
#include "MapData.h"
#include "World.h"
#include <algorithm>
#include <cctype>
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

void npc_maker::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    m_npcType         = data.GetString("NPCType", data.GetString("npctype", "npc_zombie"));
    m_npcTargetname   = data.GetString("NPCTargetname", data.GetString("npctargetname", ""));
    m_maxNPCCount     = data.GetInt("MaxNPCCount", data.GetInt("maxnpccount", -1));
    m_maxLiveChildren = data.GetInt("MaxLiveChildren", data.GetInt("maxlivechildren", 5));
    m_spawnFrequency  = data.GetFloat("SpawnFrequency", data.GetFloat("spawnfrequency", 2.0f));

    int sd = data.GetInt("StartDisabled", data.GetInt("startdisabled", 0));
    m_enabled = (sd == 0);
    m_spawnTimer = 0.0f;
}

void npc_maker::Think(World& world, float dt) {
    // Prune dead/destroyed children
    m_liveChildIds.erase(
        std::remove_if(m_liveChildIds.begin(), m_liveChildIds.end(), [&](uint32_t id) {
            Entity* child = world.GetEntityById(id);
            return !child || child->IsPendingKill();
        }),
        m_liveChildIds.end());

    if (m_allSpawnedFired && !m_allDeadFired && m_liveChildIds.empty()) {
        m_allDeadFired = true;
        FireOutput(world, "OnAllSpawnedDead", nullptr);
    }

    if (!m_enabled) return;
    if (m_maxNPCCount >= 0 && m_totalSpawned >= m_maxNPCCount) return;
    if (m_maxLiveChildren > 0 && static_cast< int >(m_liveChildIds.size()) >= m_maxLiveChildren) return;

    m_spawnTimer -= dt;
    if (m_spawnTimer <= 0.0f) {
        m_spawnTimer = std::max(0.1f, m_spawnFrequency);
        DoSpawnNPC(world, nullptr);
    }
}

void npc_maker::DoSpawnNPC(World& world, Entity* activator) {
    if (m_npcType.empty()) return;

    MapData::EntityKV rec;
    rec.classname = m_npcType;
    rec.origin    = m_position;
    rec.angles    = m_angles;
    if (!m_npcTargetname.empty()) {
        rec.kv["targetname"] = m_npcTargetname;
    }

    if (Entity* spawned = world.SpawnEntityFromRecord(rec)) {
        m_liveChildIds.push_back(spawned->GetId());
        m_totalSpawned++;
        FireOutput(world, "OnSpawnNPC", spawned);

        if (m_maxNPCCount >= 0 && m_totalSpawned >= m_maxNPCCount && !m_allSpawnedFired) {
            m_allSpawnedFired = true;
            FireOutput(world, "OnAllSpawned", activator);
        }
    }
}

void npc_maker::AcceptInput(World& world, const std::string& inputName,
                            Entity* activator, const std::string& param) {
    if (IEquals(inputName, "Spawn")) {
        DoSpawnNPC(world, activator);
        return;
    }
    if (IEquals(inputName, "SetMaxChildren")) {
        m_maxNPCCount = std::atoi(param.c_str());
        return;
    }
    if (IEquals(inputName, "SetMaxLiveChildren")) {
        m_maxLiveChildren = std::atoi(param.c_str());
        return;
    }
    if (IEquals(inputName, "SetSpawnFrequency")) {
        m_spawnFrequency = static_cast< float >(std::atof(param.c_str()));
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
