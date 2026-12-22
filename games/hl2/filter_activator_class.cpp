// games/hl2/filter_activator_class.cpp
#include "filter_activator_class.h"
#include "World.h"

void filter_activator_class::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_filterClass = data.GetString("FilterClass", data.GetString("filterclass", ""));
    m_negated = data.GetInt("Negated", data.GetInt("negated", 0)) != 0;
}

bool filter_activator_class::PassesFilter(Entity* activator) const {
    bool match = activator && activator->GetClassname() == m_filterClass;
    return m_negated ? !match : match;
}