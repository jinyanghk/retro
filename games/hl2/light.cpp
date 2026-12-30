// games/hl2/light.cpp
#include "light.h"
#include "World.h"
#include <cstdlib>
#include <sstream>

static glm::vec3 ParseColorStr(const std::string& s, const glm::vec3& def) {
    glm::vec3 out = def;
    std::istringstream iss(s);
    if (iss >> out.x >> out.y >> out.z) {
        // Source 的 _light 是 0..255
        out /= 255.0f;
        return out;
    }
    return def;
}

void light::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    int sf = data.GetInt("spawnflags", 0);
    m_on = (sf & 1) == 0;   // 1 = Start off
    m_brightness = data.GetFloat("_brightness", 1.0f);
    if (m_brightness <= 0.0f) m_brightness = 1.0f;
    m_intensity = m_on ? 1.0f : 0.0f;

    // _light "R G B [brightness_or_distance]"
    std::string lstr = data.GetString("_light", "");
    if (!lstr.empty()) {
        float r = 255.0f, g = 255.0f, b = 255.0f, extra = 0.0f;
        std::istringstream iss(lstr);
        if (iss >> r >> g >> b) {
            m_color = glm::vec3(r / 255.0f, g / 255.0f, b / 255.0f);
            if (iss >> extra) {
                if (extra > 100.0f) {
                    m_radius = extra;        // 1250 → radius
                } else if (extra > 0.0f) {
                    m_brightness = extra;    // 小值 → brightness
                }
            }
        }
    }

    // 显式 _distance / _fifty_percent_distance 覆盖
    float dist = data.GetFloat("_distance", 0.0f);
    if (dist > 0.0f) m_radius = dist;
    float fifty = data.GetFloat("_fifty_percent_distance", 0.0f);
    if (fifty > 0.0f && dist <= 0.0f) m_radius = fifty * 2.0f;

}

void light::AcceptInput(World& world, const std::string& inputName,
                        Entity* activator, const std::string& param) {
    if (inputName == "TurnOn")  { m_on = true;  m_intensity = 1.0f; return; }
    if (inputName == "TurnOff") { m_on = false; m_intensity = 0.0f; return; }
    if (inputName == "Toggle")  { m_on = !m_on; m_intensity = m_on ? 1.0f : 0.0f; return; }
    if (inputName == "SetBrightness") {
        m_brightness = (float)std::atof(param.c_str());
        if (m_brightness < 0.0f) m_brightness = 0.0f;
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}

bool light::IsDynamicLight(float outPos[3], float outColor[3],
                           float& outRadius, float& outIntensity) const {
    if (!m_on || m_intensity <= 0.0f) return false;
    outPos[0] = m_position.x;
    outPos[1] = m_position.y;
    outPos[2] = m_position.z;
    outColor[0] = m_color.x;
    outColor[1] = m_color.y;
    outColor[2] = m_color.z;
    outRadius = m_radius;
    outIntensity = m_brightness * m_intensity;
    return true;
}

static glm::vec3 AnglesToForward(const glm::vec3& angles) {
    // Source angles: x = pitch (+down in Source, -up), y = yaw, z = roll
    float pitch = glm::radians(angles.x);
    float yaw   = glm::radians(angles.y);
    glm::vec3 fwd;
    fwd.x = std::cos(pitch) * std::sin(yaw);
    fwd.y = -std::sin(pitch);
    fwd.z = std::cos(pitch) * std::cos(yaw);
    float len = glm::length(fwd);
    return (len > 0.0001f) ? (fwd / len) : glm::vec3(0.0f, -1.0f, 0.0f);
}

void light_spot::Spawn(World& world, const EntitySpawnData& data) {
    light::Spawn(world, data);

    // Source maps often specify a standalone "pitch" key that overrides angles.x
    glm::vec3 ang = m_angles;
    if (data.properties.contains("pitch")) {
        ang.x = data.GetFloat("pitch", ang.x);
    }
    m_dir = AnglesToForward(ang);
    m_target = data.GetString("target", "");

    float innerDeg = data.GetFloat("_inner_cone", 30.0f);
    float outerDeg = data.GetFloat("_cone", 45.0f);
    if (outerDeg <= 0.0f) outerDeg = 45.0f;
    if (innerDeg <= 0.0f || innerDeg > outerDeg) innerDeg = outerDeg * 0.65f;

    m_innerCos = std::cos(glm::radians(innerDeg));
    m_outerCos = std::cos(glm::radians(outerDeg));
}

void light_spot::OnMapSpawn(World& world) {
    if (!m_target.empty()) {
        auto targets = world.FindEntitiesByName(m_target);
        if (!targets.empty() && targets[0]) {
            glm::vec3 delta = targets[0]->GetPosition() - m_position;
            float len = glm::length(delta);
            if (len > 0.001f) {
                m_dir = delta / len;
            }
        }
    }
}

bool light_spot::IsDynamicLightSpot(float outPos[3], float outColor[3],
                                    float& outRadius, float& outIntensity,
                                    float outDir[3], float& outInnerCos,
                                    float& outOuterCos) const {
    if (!light::IsDynamicLight(outPos, outColor, outRadius, outIntensity)) {
        return false;
    }
    outDir[0]   = m_dir.x;
    outDir[1]   = m_dir.y;
    outDir[2]   = m_dir.z;
    outInnerCos = m_innerCos;
    outOuterCos = m_outerCos;
    return true;
}
