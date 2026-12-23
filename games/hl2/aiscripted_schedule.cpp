// aiscripted_schedule.cpp
#include "aiscripted_schedule.h"
#include "npc_monk.h"
#include "World.h"
#include <cctype>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast< unsigned char >(a[i])) !=
            std::tolower(static_cast< unsigned char >(b[i]))) {
            return false;
        }
    }
    return true;
}
} // namespace

void aiscripted_schedule::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_targetNpcName = data.GetString("m_iszEntity", data.GetString("target", ""));
    m_goalEntName   = data.GetString("goalent", "");
}

void aiscripted_schedule::AcceptInput(World& world, const std::string& inputName,
                                      Entity* activator, const std::string& param) {
    if (IEquals(inputName, "StartSchedule")) {
        glm::vec3 dest = m_position;
        if (!m_goalEntName.empty()) {
            auto goals = world.FindEntitiesByName(m_goalEntName);
            if (!goals.empty() && goals[0]) dest = goals[0]->GetPosition();
        }

        auto npcs = world.FindEntitiesByName(m_targetNpcName);
        for (Entity* npc : npcs) {
            if (auto* monk = dynamic_cast< npc_monk* >(npc)) {
                monk->SetScriptedGoal(dest, this);
            }
        }
        return;
    }
    if (IEquals(inputName, "StopSchedule")) {
        auto npcs = world.FindEntitiesByName(m_targetNpcName);
        for (Entity* npc : npcs) {
            if (auto* monk = dynamic_cast< npc_monk* >(npc)) {
                monk->ClearScriptedGoal();
            }
        }
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
