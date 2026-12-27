// games/hl2/logic_choreographed_scene.cpp
#include "logic_choreographed_scene.h"
#include "World.h"
#include "EngineContext.h"
#include "IAudio.h"
#include <fstream>
#include <nlohmann/json.hpp>

void logic_choreographed_scene::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_sceneFile = data.GetString("SceneFile", "");
    m_target1   = data.GetString("target1", "");
    printf("[choreo] %s SceneFile='%s' target1='%s'\n",
           m_targetname.c_str(), m_sceneFile.c_str(), m_target1.c_str());
}

void logic_choreographed_scene::AcceptInput(World& world, const std::string& inputName,
                                            Entity* activator, const std::string& param) {
    if (inputName == "Start") {
        if (m_running) return;
        m_running = true;
        m_time = 0.0f;

        // 读 JSON
        m_events.clear();
        if (m_ctx && m_ctx->gameRoot && !m_sceneFile.empty()) {
            std::string root = m_ctx->gameRoot;
            if (root.back() != '/' && root.back() != '\\') root += '/';
            std::string jsonPath = m_sceneFile;
            size_t dot = jsonPath.find_last_of('.');
            if (dot != std::string::npos) jsonPath = jsonPath.substr(0, dot);
            jsonPath += ".json";
            std::string fullPath = root + jsonPath;

            std::ifstream f(fullPath);
            if (f.is_open()) {
                try {
                    nlohmann::json j;
                    f >> j;
                    if (j.contains("actors") && j["actors"].is_array()) {
                        for (const auto& a : j["actors"]) {
                            for (const char* key : {"speak", "gestures", "movetos", "lookats"}) {
                                if (a.contains(key) && a[key].is_array()) {
                                    for (const auto& e : a[key]) {
                                        ChoreoEvent ev;
                                        ev.type  = key;
                                        ev.name  = e.value("name", "");
                                        ev.param = e.value("param", "");
                                        ev.time  = e.value("time", 0.0f);
                                        ev.end   = e.value("end", 0.0f);
                                        ev.fired = false;
                                        m_events.push_back(ev);
                                    }
                                }
                            }
                        }
                    }
                    printf("[choreo] %s loaded %zu events from %s\n",
                           m_targetname.c_str(), m_events.size(), fullPath.c_str());
                } catch (const std::exception& ex) {
                    printf("[choreo] %s json parse error: %s\n", m_targetname.c_str(), ex.what());
                }
            } else {
                printf("[choreo] %s missing %s\n", m_targetname.c_str(), fullPath.c_str());
            }
        }

        FireOutput(world, "OnBegin", activator);
        return;
    }
    if (inputName == "Stop") {
        m_running = false;
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}

void logic_choreographed_scene::Think(World& world, float dt) {
    Entity::Think(world, dt);
    if (!m_running) return;
    m_time += dt;

    for (auto& ev : m_events) {
        if (ev.fired) continue;
        if (ev.time <= m_time) {
            ev.fired = true;
            if (ev.type == "speak") {
                if (m_ctx && m_ctx->audio && !ev.param.empty()) {
                    m_ctx->audio->PlaySfxByPath(ev.param.c_str(), &m_position.x, 1.0f, false);
                }
            }
            // gesture/moveto/lookat: 后续接 NPC
        }
    }

    // 所有事件 fire 完 + duration 后停
    bool allDone = true;
    for (const auto& ev : m_events) if (!ev.fired) { allDone = false; break; }
    if (allDone && m_time >= 14.7f) {
        m_running = false;
        FireOutput(world, "OnEnd", nullptr);
    }
}