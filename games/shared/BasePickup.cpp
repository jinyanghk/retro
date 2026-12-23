#include "BasePickup.h"
#include "World.h"
#include <glm/glm.hpp>

void BasePickup::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    std::string kvModel = data.GetString("model", "");
    if (!kvModel.empty()) m_modelName = kvModel;

    int sd = data.GetInt("startdisabled", data.GetInt("StartDisabled", 0));
    m_enabled = (sd == 0);
}

void BasePickup::Think(World& world, float dt) {
    (void)dt;
    if (!m_enabled || IsPendingKill()) return;

    glm::vec3 playerPos = world.GetPlayerPosition();
    // Check horizontal and vertical proximity against player capsule center
    glm::vec3 delta = playerPos - m_position;
    float horizDistSq = delta.x * delta.x + delta.z * delta.z;
    if (horizDistSq <= m_pickupRadius * m_pickupRadius && std::abs(delta.y) <= 56.0f) {
        if (OnPickup(world)) {
            Entity* playerEnt = world.GetPlayerEntity();
            FireOutput(world, "OnPlayerTouch", playerEnt);
            if (m_isWeaponPickup) {
                FireOutput(world, "OnPlayerPickup", playerEnt);
            }
            m_enabled = false;
            MarkForKill();
        }
    }
}
