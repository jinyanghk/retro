// games/hl2/scripted_sequence.cpp
#include "scripted_sequence.h"
#include "World.h"

void scripted_sequence::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_targetEntity = data.GetString("m_iszEntity", data.GetString("target", ""));
    m_playSequence = data.GetString("m_iszPlay", data.GetString("m_iszIdle", ""));
}

void scripted_sequence::AcceptInput(World& world, const std::string& inputName,
                                    Entity* activator, const std::string& param) {
    if (inputName == "BeginSequence") {
        if (m_running) return;
        m_running = true;
        FireOutput(world, "OnBegin", activator);
        // 阶段 6: 通知 m_targetEntity 的 NPC 播 m_playSequence
        return;
    }
    if (inputName == "EndSequence") {
        if (!m_running) return;
        m_running = false;
        FireOutput(world, "OnEnd", activator);
        return;
    }
    if (inputName == "CancelSequence") {
        m_running = false;
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}