// games/hl2/ambient_generic.cpp
#include "ambient_generic.h"
#include "World.h"
#include "EngineContext.h"
#include "IAudio.h"
#include <cstdlib>

void ambient_generic::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_soundName = data.GetString("message", "");
    m_loop = (data.GetInt("spawnflags", 0) & 1) != 0;  // 1 = Play Everywhere / loop
    m_playing = (data.GetInt("spawnflags", 0) & 16) != 0;  // 16 = Start Silent 的反
    m_volume = data.GetFloat("health", 10.0f);  // Source 的 ambient_generic 用 health 当音量 0..10
    if (m_volume > 10.0f) m_volume = 1.0f;
    else m_volume /= 10.0f;
}

void ambient_generic::AcceptInput(World& world, const std::string& inputName,
                                  Entity* activator, const std::string& param) {
    if (inputName == "PlaySound" || inputName == "ToggleSound") {
        if (inputName == "ToggleSound" && m_playing) {
            m_playing = false;
            return;
        }
        m_playing = true;
        // 阶段 6: 调 audio->PlaySfxByPath(m_soundName, ...)
        return;
    }
    if (inputName == "StopSound") {
        m_playing = false;
        return;
    }
    if (inputName == "Volume") {
        float v = (float)std::atof(param.c_str());
        m_volume = (v > 10.0f ? v / 10.0f : v);
        return;
    }
    if (inputName == "Pitch") {
        // 存 m_pitch，阶段 6 接
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}