#pragma once

#include "Entity.h"
#include <string>
#include <vector>

class npc_maker : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

protected:
    virtual void DoSpawnNPC(World& world, Entity* activator);

    std::string m_npcType = "npc_zombie";
    std::string m_npcTargetname;
    int   m_maxNPCCount = -1;      // -1 = infinite
    int   m_maxLiveChildren = 5;
    float m_spawnFrequency = 2.0f;
    float m_spawnTimer = 0.0f;

    int   m_totalSpawned = 0;
    bool  m_allSpawnedFired = false;
    bool  m_allDeadFired = false;
    std::vector< uint32_t > m_liveChildIds;
};
