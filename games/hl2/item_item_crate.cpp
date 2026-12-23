#include "item_item_crate.h"
#include "MapData.h"
#include "World.h"

void item_item_crate::Spawn(World& world, const EntitySpawnData& data) {
    EntitySpawnData crateData = data;
    if (crateData.GetString("model", "").empty()) {
        crateData.properties["model"] = "models/items/item_item_crate.gltf";
    }
    if (crateData.GetFloat("health", 0.0f) <= 0.0f) {
        crateData.properties["health"] = "25";
    }

    prop_physics::Spawn(world, crateData);

    m_itemClass = data.GetString("ItemClass", data.GetString("itemclass", "item_healthkit"));
    m_itemCount = data.GetInt("ItemCount", data.GetInt("itemcount", 1));
    if (m_itemCount < 1) m_itemCount = 1;
    m_spawnedContents = false;
}

void item_item_crate::TakeDamage(World& world, float damage, Entity* attacker, const glm::vec3& impulse) {
    prop_physics::TakeDamage(world, damage, attacker, impulse);

    if (IsPendingKill() && !m_spawnedContents && !m_itemClass.empty()) {
        m_spawnedContents = true;
        for (int i = 0; i < m_itemCount; ++i) {
            MapData::EntityKV rec;
            rec.classname = m_itemClass;
            rec.origin = m_position + glm::vec3(0.0f, 8.0f + static_cast< float >(i) * 4.0f, 0.0f);
            world.SpawnEntityFromRecord(rec);
        }
    }
}
