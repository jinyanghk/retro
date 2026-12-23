#pragma once

#include "prop_physics.h"

class func_physbox : public prop_physics {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
};
