#pragma once

#include "../Entity.h"

class weapon_pistol : public Entity {
    std::string GetRenderModel() const override {
        return "models/weapons/w_pistol.gltf"; 
    }
};