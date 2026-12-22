#pragma once
#include "trigger_multiple.h"

class trigger_once : public trigger_multiple {
public:
    void Spawn(World& world, const EntitySpawnData& data) override {
        trigger_multiple::Spawn(world, data);
        m_fireOnce = true;
    }
};