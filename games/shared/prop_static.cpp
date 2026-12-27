// games/shared/prop_static.cpp
#include "prop_static.h"
#include "World.h"

void prop_static::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_model = data.GetString("model", "");
}