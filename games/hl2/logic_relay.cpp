// games/hl2/logic_relay.cpp
#include "logic_relay.h"
#include "World.h"

void logic_relay::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_wait = data.GetFloat("wait", 0.0f);
    int sd = data.GetInt("startdisabled", data.GetInt("StartDisabled", 0));
    m_enabled = (sd == 0);
    m_triggerOnce = (data.GetInt("spawnflags", 0) & 1) != 0;  // 1 = Only trigger once
    m_triggered = false;
}

void logic_relay::Think(World& world, float dt) {
    // 无需每帧动作；cooldown 用 world.m_time 比较
}

void logic_relay::AcceptInput(World& world, const std::string& inputName,
                              Entity* activator, const std::string& param) {
    if (inputName == "Trigger") {
        if (!m_enabled) return;
        if (m_triggerOnce && m_triggered) return;
        if (world.m_time < m_nextTriggerTime) return;

        m_triggered = true;
        m_nextTriggerTime = world.m_time + m_wait;
        FireOutput(world, "OnTrigger", activator, param);
        return;
    }
    if (inputName == "CancelPending") {
        // 阶段 3 简化：不动 m_ioQueue；后续可清 source 是它的队列项
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}