#include "math_counter.h"
#include "World.h"

#include <cstdlib>

void math_counter::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    m_value = data.GetFloat("startvalue", 0.0f);
    m_min   = data.GetFloat("min", 0.0f);
    m_max   = data.GetFloat("max", 0.0f);
    m_hitMinFired = false;
    m_hitMaxFired = false;
}

void math_counter::AcceptInput(World& world, const std::string& inputName,
                               Entity* activator, const std::string& param) {
    auto fireThresholds = [&]() {
        if (m_value <= m_min && !m_hitMinFired) {
            m_hitMinFired = true;
            FireOutput(world, "OnHitMin", activator);
        } else if (m_value > m_min) {
            m_hitMinFired = false;
        }
        if (m_value >= m_max && !m_hitMaxFired) {
            m_hitMaxFired = true;
            FireOutput(world, "OnHitMax", activator);
        } else if (m_value < m_max) {
            m_hitMaxFired = false;
        }
    };

    if (inputName == "Add") {
        m_value += (float)std::atof(param.c_str());
        fireThresholds();
        return;
    }
    if (inputName == "Subtract") {
        m_value -= (float)std::atof(param.c_str());
        fireThresholds();
        return;
    }
    if (inputName == "SetValue") {
        m_value = (float)std::atof(param.c_str());
        fireThresholds();
        return;
    }
    if (inputName == "SetValueNoFire") {
        m_value = (float)std::atof(param.c_str());
        return;
    }
    if (inputName == "SetHitMin") {
        m_min = (float)std::atof(param.c_str());
        return;
    }
    if (inputName == "SetHitMax") {
        m_max = (float)std::atof(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}