// games/hl2/env_firesource.cpp
#include "env_firesource.h"
#include "World.h"

void env_firesource::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_radius = data.GetFloat("fireradius", 64.0f);
    m_damage = data.GetFloat("firedamage", 10.0f);
}

void env_firesource::Think(World& world, float dt) {
    Entity::Think(world, dt);
    if (!m_enabled) return;

    // 每 0.25s 对半径内实体造成伤害（避免每帧扫全部实体）
    m_accum += dt;
    if (m_accum < 0.25f) return;
    float step = m_accum;
    m_accum = 0.0f;

    // 找半径内的可伤害实体（npc_* / prop_physics / !player）
    // 用 World::RadiusDamage 直接给范围伤害
    world.RadiusDamage(m_position, m_radius,
                       m_damage * step,     // 按 step 缩放（每秒 m_damage）
                       0.0f,                // 无击退
                       this);
}