// games/hl2/filter_activator_name.cpp
#include "filter_activator_name.h"
#include "World.h"

void filter_activator_name::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_filterName = data.GetString("filtername", "");
    m_negated = data.GetInt("Negated", data.GetInt("negated", 0)) != 0;
}

bool filter_activator_name::PassesFilter(Entity* activator) const {
    bool match = activator && activator->GetTargetname() == m_filterName;
    return m_negated ? !match : match;
}