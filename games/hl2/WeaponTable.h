// games/hl2/WeaponTable.h
#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <string>

struct WeaponViewData {
    glm::vec3 offset;
    glm::vec3 rotation;
    glm::vec3 scale;
    std::string modelPath;
    std::string fireSound;
    std::string reloadSound;
};

inline const std::unordered_map<int, WeaponViewData>& GetWeaponViewTable() {
    static std::unordered_map<int, WeaponViewData> table = {
        { 0, { glm::vec3(0.0f, 0.0f, 0.1f), glm::vec3(0.0f, -180.0f, 0.0f), glm::vec3(0.02f), "models/weapons/v_pistol_dx7.gltf", "sound/weapons/pistol/pistol_fire2.wav", "sound/weapons/pistol/pistol_reload1.wav" } }, 
        { 1, { glm::vec3(0.0f, 0.0f, 0.1f), glm::vec3(0.0f, -180.0f, 0.0f), glm::vec3(0.02f), "models/weapons/v_crossbow.gltf", "sound/weapons/crossbow/fire1.wav", "sound/weapons/crossbow/reload1.wav" } }, 
        { 2, { glm::vec3(0.0f, 0.0f, 0.1f), glm::vec3(0.0f, -180.0f, 0.0f), glm::vec3(0.02f), "models/weapons/v_physcannon.gltf", "sound/weapons/physcannon/physcannon_dryfire.wav", "sound/weapons/physcannon/physcannon_pickup.wav" } } 
    };
    return table;
}