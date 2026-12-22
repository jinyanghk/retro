// games/hl2/env_spark.h
#pragma once
#include "Entity.h"

class env_spark : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
private:
    bool m_enabled = true;
    float m_sparkCount = 8.0f;
};