// games/hl2/logic_choreographed_scene.h
#pragma once
#include "Entity.h"
#include <string>
#include <vector>

struct ChoreoEvent {
    std::string type;
    std::string name;
    std::string param;
    float time = 0.0f;
    float end = 0.0f;
    bool fired = false;
};

class logic_choreographed_scene : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void Think(World& world, float dt) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;
    const std::string& GetTarget1() const { return m_target1; }
private:
    Entity* FindTarget(World& world) const;
    std::string m_sceneFile;
    std::string m_target1;
    bool m_running = false;
    float m_time = 0.0f;
    float m_duration = 14.7f;   // 从 JSON 读，默认 14.7
    std::vector<ChoreoEvent> m_events;
};