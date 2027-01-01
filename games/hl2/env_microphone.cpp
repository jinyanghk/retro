#include "env_microphone.h"
#include "World.h"

void env_microphone::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    m_enabled = (sf & 1) == 0;        // 1 = Start Disabled（默认启用）
    m_radius = data.GetFloat("radius", data.GetFloat("soundradius", 512.0f));
    m_delay  = data.GetFloat("delay", 0.3f);
    m_cooldown = m_delay;
}

void env_microphone::AcceptInput(World& world, const std::string& inputName,
                                 Entity* activator, const std::string& param)  {
    if (inputName == "Enable")  { m_enabled = true; m_fired = false; m_cooldown = m_delay; return; }
    if (inputName == "Disable") { m_enabled = false; return; }
    if (inputName == "Toggle")  { m_enabled = !m_enabled; if (m_enabled) { m_fired=false; m_cooldown=m_delay; } return; }
    Entity::AcceptInput(world, inputName, activator, param);
}

void env_microphone::Think(World& world, float dt) {
    Entity::Think(world, dt);
    if (!m_enabled || m_fired) return;
    m_cooldown -= dt;
    if (m_cooldown > 0.0f) return;
    // 到时间：触发 OnHeardSound（简化：不依赖 env_fire 检测）
    m_fired = true;
    FireOutput(world, "OnHeardSound", nullptr);
}