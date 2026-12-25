// games/hl2/ambient_generic.h
#pragma once
#include "Entity.h"
#include <string>

class ambient_generic : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
    bool IsPlaying() const { return m_playing; }
private:
    void StopCurrent();

    std::string m_soundName;
    bool m_playing = false;
    bool m_loop = true;
    float m_volume = 1.0f;
    float m_pitch = 1.0f;      // 暂存，IAudio 暂无 SetPitch
    uint32_t m_handle = 0;     // OpenAL source ID，0 = 无
};