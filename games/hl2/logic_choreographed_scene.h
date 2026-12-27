// games/hl2/logic_choreographed_scene.h
#pragma once
#include "Entity.h"
#include <string>
#include <vector>

struct ChoreoEvent {
    std::string type;   // speak / gesture / moveto / lookat
    std::string name;   // event name
    std::string param;  // param (soundscript key / gesture name / target)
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
private:
    std::string m_sceneFile;
    std::string m_target1;
    bool m_running = false;
    float m_time = 0.0f;
    std::vector<ChoreoEvent> m_events;
};