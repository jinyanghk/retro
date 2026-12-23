// npc_headcrab_black.h
#pragma once
#include "npc_headcrab.h"

class npc_headcrab_black : public npc_headcrab {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
};
