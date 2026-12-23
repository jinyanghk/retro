// games/hl2/func_brush.h
#pragma once
#include "Entity.h"

class func_brush : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
};