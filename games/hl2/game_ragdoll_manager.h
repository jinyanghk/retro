// game_ragdoll_manager.h
#pragma once
#include "Entity.h"

class game_ragdoll_manager : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
    int GetMaxRagdollCount() const { return m_maxRagdollCount; }

private:
    int m_maxRagdollCount = -1;
};
