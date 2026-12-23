#include "point_angularvelocitysensor.h"
#include "World.h"
#include <cctype>
#include <cmath>
#include <cstdio>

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

void point_angularvelocitysensor::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_targetEntityName = data.GetString("target", "");
    m_threshold        = data.GetFloat("threshold", 0.0f);
    m_enabled          = (data.GetInt("StartDisabled", data.GetInt("startdisabled", 0)) == 0);
    m_hasPrev          = false;
    m_lastState        = 0;
}

void point_angularvelocitysensor::Think(World& world, float dt) {
    if (!m_enabled || dt <= 1e-5f || m_targetEntityName.empty()) return;

    auto targets = world.FindEntitiesByName(m_targetEntityName);
    if (targets.empty() || !targets[0]) return;

    glm::vec3 curAngles = targets[0]->GetAngles();
    if (!m_hasPrev) {
        m_prevAngles = curAngles;
        m_hasPrev = true;
        return;
    }

    glm::vec3 delta = curAngles - m_prevAngles;
    m_prevAngles = curAngles;
    m_lastAngVel = glm::length(delta) / dt;

    Evaluate(world, targets[0], false);
}

void point_angularvelocitysensor::Evaluate(World& world, Entity* activator, bool forceFire) {
    constexpr float kEps = 0.5f;
    int newState = 0;
    if (m_lastAngVel > m_threshold + kEps)      newState = 1;
    else if (m_lastAngVel < m_threshold - kEps) newState = -1;

    if (forceFire || newState != m_lastState) {
        m_lastState = newState;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.2f", m_lastAngVel);
        FireOutput(world, "AngularVelocity", activator, buf);

        if (newState > 0)      FireOutput(world, "OnGreaterThan", activator);
        else if (newState < 0) FireOutput(world, "OnLessThan", activator);
        else                   FireOutput(world, "OnEqualTo", activator);
    }
}

void point_angularvelocitysensor::AcceptInput(World& world, const std::string& inputName,
                                              Entity* activator, const std::string& param) {
    if (IEquals(inputName, "Test")) {
        Evaluate(world, activator, true);
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
