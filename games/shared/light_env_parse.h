#pragma once
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <sstream>
#include <cmath>

namespace LightEnvParse {
inline glm::vec3 AnglesToForward(const glm::vec3& angles) {
    float pitch = glm::radians(angles.x);
    float yaw   = glm::radians(angles.y);
    glm::vec3 fwd;
    fwd.x = std::cos(pitch) * std::sin(yaw);
    fwd.y = -std::sin(pitch);
    fwd.z = std::cos(pitch) * std::cos(yaw);
    float len = glm::length(fwd);
    return (len > 0.0001f) ? (fwd / len) : glm::vec3(0.0f, 1.0f, 0.0f);
}

inline bool ParseGlobalLight(const nlohmann::json& properties,
                             glm::vec3& outSunDir,
                             glm::vec3& outSunColor,
                             glm::vec3& outAmbient) {
    auto parseRGB = [](const std::string& s, glm::vec3& outCol, float& outBright) {
        float r = 255.0f, g = 255.0f, b = 255.0f, br = 200.0f;
        std::istringstream iss(s);
        if (iss >> r >> g >> b) {
            outCol = glm::vec3(r / 255.0f, g / 255.0f, b / 255.0f);
            if (iss >> br) { }
        }
        outBright = (br > 0.0f) ? (br / 255.0f) : 0.0f;
    };
    std::string lstr, astr;
    float pitch = -45.0f;
    if (properties.is_object()) {
        if (properties.contains("_light") && properties["_light"].is_string())
            lstr = properties["_light"].get<std::string>();
        if (properties.contains("_ambient") && properties["_ambient"].is_string())
            astr = properties["_ambient"].get<std::string>();
        if (properties.contains("pitch")) {
            if (properties["pitch"].is_string())
                pitch = (float)std::atof(properties["pitch"].get<std::string>().c_str());
            else if (properties["pitch"].is_number())
                pitch = properties["pitch"].get<float>();
        }
    }
    if (lstr.empty() && astr.empty()) return false;

    glm::vec3 sc(1.0f), ac(0.2f);
    float sb = 0.0f, ab = 0.0f;
    if (!lstr.empty()) parseRGB(lstr, sc, sb);
    if (!astr.empty()) parseRGB(astr, ac, ab);
    outSunColor = glm::min(sc * sb, glm::vec3(1.0f));   // 或 * 0.5
    outAmbient  = glm::min(ac * ab, glm::vec3(0.5f));
    outSunDir = AnglesToForward(glm::vec3(pitch, 0.0f, 0.0f));
    return true;
}
}