#include "point_spotlight.h"
#include "World.h"

#include <cstdio>
#include <cstdlib>

void point_spotlight::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    // Source: spawnflags 1 = Start On
    int sf = data.GetInt("spawnflags", 0);
    m_lightOn = (sf & 1) != 0;

    m_spotLength = data.GetFloat("SpotLength", 256.0f);
    m_spotWidth  = data.GetFloat("SpotWidth", 32.0f);
    m_brightness = 1.0f;
    m_color = glm::vec3(1.0f, 1.0f, 1.0f);

    // _light / _lightHDR 颜色（"R G B" 或 "R G B brightness"）
    std::string lc = data.GetString("_light", "");
    if (!lc.empty()) {
        float r = 255, g = 255, b = 255, br = 1.0f;
        int n = sscanf(lc.c_str(), "%f %f %f %f", &r, &g, &b, &br);
        if (n >= 3) m_color = glm::vec3(r / 255.0f, g / 255.0f, b / 255.0f);
        if (n >= 4 && br > 0.0f) m_brightness = br;
    }
}

void point_spotlight::Think(World& world, float dt) {
    // 运行时无动作；渲染侧阶段 6 读 IsLightOn/GetLightColor
}

void point_spotlight::AcceptInput(World& world, const std::string& inputName,
                                  Entity* activator, const std::string& param) {
    if (inputName == "LightOn")  { m_lightOn = true;  return; }
    if (inputName == "LightOff") { m_lightOn = false; return; }
    if (inputName == "Toggle")   { m_lightOn = !m_lightOn; return; }

    if (inputName == "SetLightColor") {
        float r = 255, g = 255, b = 255;
        int n = sscanf(param.c_str(), "%f %f %f", &r, &g, &b);
        if (n >= 3) m_color = glm::vec3(r / 255.0f, g / 255.0f, b / 255.0f);
        return;
    }
    if (inputName == "SetBrightness") {
        float br = (float)std::atof(param.c_str());
        if (br > 0.0f) m_brightness = br;
        return;
    }
    if (inputName == "SetSpotLength") {
        m_spotLength = (float)std::atof(param.c_str());
        return;
    }
    if (inputName == "SetSpotWidth") {
        m_spotWidth = (float)std::atof(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}