#pragma once

#include "prop_physics.h"
#include <string>

class item_item_crate : public prop_physics {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void TakeDamage(World& world, float damage, Entity* attacker, const glm::vec3& impulse) override;

private:
    std::string m_itemClass = "item_healthkit";
    int         m_itemCount = 1;
    bool        m_spawnedContents = false;
};
