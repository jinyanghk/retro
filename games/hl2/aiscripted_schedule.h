// aiscripted_schedule.h
#pragma once

#include "Entity.h"
#include <string>

class aiscripted_schedule : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

private:
    std::string m_targetNpcName;
    std::string m_goalEntName;
};
