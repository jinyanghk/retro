// games/hl2/scripted_sequence.h
#pragma once
#include "Entity.h"
#include <string>

class scripted_sequence : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
private:
    std::string m_targetEntity;
    std::string m_playSequence;
    bool m_running = false;
};