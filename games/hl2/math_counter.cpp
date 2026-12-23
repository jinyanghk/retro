#include "math_counter.h"
#include "World.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string FormatCounterValue(float v) {
    // Emit clean integer string when whole number, otherwise compact float
    if (std::fabs(v - std::round(v)) < 1e-4f) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round(v)));
        return buf;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4g", v);
    return buf;
}
} // namespace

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
        bool hasBounds = (m_min != 0.0f || m_max != 0.0f) && (m_max >= m_min);
        if (hasBounds) {
            m_value = std::clamp(m_value, m_min, m_max);
        }

        FireOutput(world, "OutValue", activator, FormatCounterValue(m_value));

        if (hasBounds) {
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
        }
    };

    if (IEquals(inputName, "Add")) {
        m_value += static_cast<float>(std::atof(param.c_str()));
        fireThresholds();
        return;
    }
    if (IEquals(inputName, "Subtract")) {
        m_value -= static_cast<float>(std::atof(param.c_str()));
        fireThresholds();
        return;
    }
    if (IEquals(inputName, "SetValue")) {
        m_value = static_cast<float>(std::atof(param.c_str()));
        fireThresholds();
        return;
    }
    if (IEquals(inputName, "SetValueNoFire")) {
        m_value = static_cast<float>(std::atof(param.c_str()));
        bool hasBounds = (m_min != 0.0f || m_max != 0.0f) && (m_max >= m_min);
        if (hasBounds) m_value = std::clamp(m_value, m_min, m_max);
        m_hitMinFired = hasBounds && (m_value <= m_min);
        m_hitMaxFired = hasBounds && (m_value >= m_max);
        return;
    }
    if (IEquals(inputName, "GetValue")) {
        FireOutput(world, "OutValue", activator, FormatCounterValue(m_value));
        return;
    }
    if (IEquals(inputName, "SetHitMin")) {
        m_min = static_cast<float>(std::atof(param.c_str()));
        m_hitMinFired = false;
        fireThresholds();
        return;
    }
    if (IEquals(inputName, "SetHitMax")) {
        m_max = static_cast<float>(std::atof(param.c_str()));
        m_hitMaxFired = false;
        fireThresholds();
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
