// games/hl2/filter_activator_name.h
#pragma once
#include "Entity.h"
#include <string>

class filter_activator_name : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    bool PassesFilter(Entity* activator) const;
private:
    std::string m_filterName;
    bool m_negated = false;
};