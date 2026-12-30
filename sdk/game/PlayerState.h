#pragma once
#include <glm/glm.hpp>
#include <cmath>
#include <cstdint>

struct PlayerState {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    float camYaw = 0.0f;
    float camPitch = 0.0f;
    float radius = 16.0f;
    float height = 72.0f;
    float halfHeight = 36.0f;
    float eyeHeight = 28.0f;

    float moveSpeed = 240.0f;
    float jumpSpeed = 260.0f;
    float mouseSensitivity = 0.15f;

    float health = 100.0f;
    float armor  = 0.0f;
    bool  hasSuit = false;
    uint32_t ownedWeapons = 0x7u; // Default bitmask for weapons 0, 1, 2
    int   ammo[8] = { 60, 24, 0, 0, 0, 0, 0, 0 };
    bool  isGrounded = false;

    float damageTimer = 0.0f;
    float shakeTimer = 0.0f;
    float shakeAmount = 0.0f;

    bool      navDebugEnabled = false;
    bool      flashlightOn    = false;

    glm::vec3 GetEyePos() const { return pos + glm::vec3(0.0f, eyeHeight, 0.0f); }
    glm::vec3 GetForward() const {
        float y = glm::radians(camYaw);
        float p = glm::radians(camPitch);
        return glm::normalize(glm::vec3(
            std::cos(y) * std::cos(p),
            std::sin(p),
            std::sin(y) * std::cos(p)));
    }
};
