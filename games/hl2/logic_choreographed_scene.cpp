// games/hl2/logic_choreographed_scene.cpp
#include "logic_choreographed_scene.h"
#include "World.h"
#include "EngineContext.h"
#include "IAudio.h"
#include "npc_monk.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include <cmath>

void logic_choreographed_scene::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_sceneFile = data.GetString("SceneFile", "");
    m_target1   = data.GetString("target1", "");
    printf("[choreo] %s SceneFile='%s' target1='%s'\n",
           m_targetname.c_str(), m_sceneFile.c_str(), m_target1.c_str());
}

Entity* logic_choreographed_scene::FindTarget(World& world) const {
    if (m_target1.empty()) return nullptr;
    auto targets = world.FindEntitiesByName(m_target1);
    Entity* best = nullptr;
    float bestDist = 1e9f;
    for (Entity* t : targets) {
        if (!t || t->IsPendingKill()) continue;
        float d = glm::length(t->GetPosition() - m_position);
        if (d < bestDist) { bestDist = d; best = t; }
    }
    return best;
}

void logic_choreographed_scene::AcceptInput(World& world, const std::string& inputName,
                                            Entity* activator, const std::string& param) {
    if (inputName == "Start") {
        if (m_running) return;
        m_running = true;
        m_time = 0.0f;
        m_events.clear();
        m_duration = 14.7f;

        if (m_ctx && m_ctx->gameRoot && !m_sceneFile.empty()) {
            std::string root = m_ctx->gameRoot;
            if (!root.empty() && root.back() != '/' && root.back() != '\\') root += '/';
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
                    if (j.contains("duration") && j["duration"].is_number())
                        m_duration = j["duration"].get<float>() + 0.1f;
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
                    printf("[choreo] %s loaded %zu events, duration=%.2f\n",
                           m_targetname.c_str(), m_events.size(), m_duration);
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
        FireOutput(world, "OnEnd", activator);
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}

void logic_choreographed_scene::Think(World& world, float dt) {
    Entity::Think(world, dt);
    if (!m_running) return;
    m_time += dt;

    Entity* target = FindTarget(world);
    npc_monk* monk = dynamic_cast<npc_monk*>(target);

    for (auto& ev : m_events) {
        if (ev.fired) continue;
        if (ev.time <= m_time) {
            ev.fired = true;

            if (ev.type == "speak") {
                if (m_ctx && m_ctx->audio && !ev.param.empty()) {
                    m_ctx->audio->PlaySfxByPath(ev.param.c_str(), &m_position.x, 1.0f, false);
                }
            }
            else if (ev.type == "gestures") {
                if (monk && !ev.param.empty() && ev.param != "NULL") {
                    monk->SetAnimName(ev.param);
                    printf("[choreo] %s gesture '%s' -> %s\n",
                           m_targetname.c_str(), ev.param.c_str(), m_target1.c_str());
                }
            }
            else if (ev.type == "movetos") {
                if (monk && !ev.param.empty()) {
                    // param 是 scripted_sequence 的 targetname，找它的位置
                    glm::vec3 goal = m_position;
                    auto seqs = world.FindEntitiesByName(ev.param);
                    if (!seqs.empty()) goal = seqs[0]->GetPosition();
                    monk->SetScriptedGoal(goal, this);
                    monk->SetAnimName("a_walk");
                    printf("[choreo] %s moveto '%s' -> (%.0f,%.0f,%.0f)\n",
                           m_targetname.c_str(), ev.param.c_str(), goal.x, goal.y, goal.z);
                }
            }
            else if (ev.type == "lookats") {
                // 暂时不处理
            }
        }
    }

    // 所有事件 fire 完 + duration 后停
    bool allDone = true;
    for (const auto& ev : m_events) if (!ev.fired) { allDone = false; break; }
    if (allDone && m_time >= m_duration) {
        m_running = false;
        FireOutput(world, "OnEnd", nullptr);
    }
}