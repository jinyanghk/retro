#include "func_physbox.h"
#include "World.h"

void func_physbox::Spawn(World& world, const EntitySpawnData& data) {
    prop_physics::Spawn(world, data);

    // Brush entities derive half-extents directly from their brush bounding box
    glm::vec3 size = m_bboxMaxs - m_bboxMins;
    if (size.x > 0.1f && size.y > 0.1f && size.z > 0.1f) {
        m_halfExtents = size * 0.5f;
    }
}
