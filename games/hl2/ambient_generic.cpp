// games/hl2/ambient_generic.cpp
#include "ambient_generic.h"
#include "World.h"
#include "EngineContext.h"
#include "IAudio.h"
#include <cstdlib>

void ambient_generic::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_soundName = data.GetString("message", "");
    int sf = data.GetInt("spawnflags", 0);
    m_loop    = (sf & 32) == 0;   // 32 = Not Looped
    m_playing = (sf & 16) == 0;   // 16 = Start Silent
    m_volume = data.GetFloat("health", 10.0f);
    if (m_volume > 10.0f) m_volume = 1.0f;
    else m_volume /= 10.0f;

    if (m_playing && !m_soundName.empty() && m_ctx && m_ctx->audio) {
        m_handle = m_ctx->audio->PlaySfxByPath(m_soundName.c_str(),
                                               &m_position.x, m_volume, m_loop);
    }
}

void ambient_generic::StopCurrent() {
    m_playing = false;
    if (m_handle && m_ctx && m_ctx->audio) {
        m_ctx->audio->StopSfx(m_handle);
    }
    m_handle = 0;
}

void ambient_generic::AcceptInput(World& world, const std::string& inputName,
                                  Entity* activator, const std::string& param) {
    if (inputName == "PlaySound" || inputName == "ToggleSound") {
        if (inputName == "ToggleSound" && m_playing) {
            StopCurrent();
            return;
        }
        if (m_soundName.empty() || !m_ctx || !m_ctx->audio) {
            m_playing = true;  // 保持逻辑状态，声音无法播
            return;
        }
        // 先停旧 handle，避免轮询池叠音
        if (m_handle && m_ctx->audio) {
            m_ctx->audio->StopSfx(m_handle);
            m_handle = 0;
        }
        m_playing = true;
        m_handle = m_ctx->audio->PlaySfxByPath(m_soundName.c_str(),
                                               &m_position.x, m_volume, m_loop);
        return;
    }
    if (inputName == "StopSound") {
        StopCurrent();
        return;
    }
    if (inputName == "Volume") {
        float v = (float)std::atof(param.c_str());
        float newVol = (v > 10.0f ? v / 10.0f : v);
        if (newVol != m_volume) {
            m_volume = newVol;
            if (m_playing && m_ctx && m_ctx->audio) {
                // IAudio 暂无 SetVolume，重启以应用新音量
                if (m_handle) m_ctx->audio->StopSfx(m_handle);
                m_handle = m_ctx->audio->PlaySfxByPath(m_soundName.c_str(),
                                                       &m_position.x, m_volume, m_loop);
            }
        }
        return;
    }
    if (inputName == "Pitch") {
        // IAudio 暂无 SetPitch，暂存
        m_pitch = (float)std::atof(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}