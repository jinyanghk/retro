#include "shadow_control.h"
#include "World.h"

#include <cstdio>
#include <cstdlib>
#include <cmath>

void shadow_control::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    std::string col = data.GetString("color", "");
    if (!col.empty()) {
        float r = 128, g = 128, b = 128;
        int n = sscanf(col.c_str(), "%f %f %f", &r, &g, &b);
        if (n >= 3) m_shadowColor = glm::vec3(r / 255.0f, g / 255.0f, b / 255.0f);
    }

    m_shadowDistance = data.GetFloat("distance", 256.0f);

    // angles: Source "pitch yaw roll"，shadow 方向从 pitch/yaw 推
    float pitch = m_angles.x;
    float yaw   = m_angles.y;
    float pr = pitch * 3.14159265f / 180.0f;
    float yr = yaw   * 3.14159265f / 180.0f;
    m_shadowDir = glm::normalize(glm::vec3(
        std::cos(pr) * std::cos(yr),
        -std::sin(pr),
        std::cos(pr) * std::sin(yr)));
}

void shadow_control::AcceptInput(World& world, const std::string& inputName,
                                 Entity* activator, const std::string& param) {
    if (inputName == "Color") {
        float r = 128, g = 128, b = 128;
        int n = sscanf(param.c_str(), "%f %f %f", &r, &g, &b);
        if (n >= 3) m_shadowColor = glm::vec3(r / 255.0f, g / 255.0f, b / 255.0f);
        return;
    }
    if (inputName == "SetAngles") {
        float p = 0, y = 0, r = 0;
        int n = sscanf(param.c_str(), "%f %f %f", &p, &y, &r);
        if (n >= 2) {
            m_angles.x = p;
            m_angles.y = y;
            m_angles.z = r;
            float pr = p * 3.14159265f / 180.0f;
            float yr = y * 3.14159265f / 180.0f;
            m_shadowDir = glm::normalize(glm::vec3(
                std::cos(pr) * std::cos(yr),
                -std::sin(pr),
                std::cos(pr) * std::sin(yr)));
        }
        return;
    }
    if (inputName == "SetShadowDistance") {
        m_shadowDistance = (float)std::atof(param.c_str());
        return;
    }
    if (inputName == "Disable") { m_enabled = false; return; }
    if (inputName == "Enable")  { m_enabled = true;  return; }
    Entity::AcceptInput(world, inputName, activator, param);
}