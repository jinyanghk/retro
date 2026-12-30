#pragma once
#include <cstdint>
#include "IRenderer.h"

enum InputButtons : uint32_t {
    IN_JUMP       = 1 << 0,
    IN_FIRE       = 1 << 1,
    IN_RELOAD     = 1 << 2,
    IN_USE        = 1 << 3,
    IN_CROUCH     = 1 << 4,
    IN_SPRINT     = 1 << 5,
    IN_FLASHLIGHT = 1 << 6,
};

// Client -> Engine -> Server
struct PlayerInputCmd {
    uint32_t commandNumber = 0;
    float    dt            = 0.0f;
    float    forwardMove   = 0.0f; // -1..1 (W/S)
    float    sideMove      = 0.0f; // -1..1 (A/D)
    float    yaw           = 0.0f;
    float    pitch         = 0.0f;
    uint32_t buttons       = 0;
    int32_t  weaponSelect  = -1;   // -1 = no change, 0..N = requested slot
    bool     mouseCaptured = true;
    bool     consoleOpen   = false;
};

// Server -> Engine -> Client
struct PlayerStatePOD {
    float    eyePos[3]        = {0.0f, 0.0f, 0.0f};
    float    viewForward[3]   = {0.0f, 0.0f, -1.0f};
    float    camYaw           = 0.0f;
    float    camPitch         = 0.0f;
    float    health           = 100.0f;
    int32_t  activeWeapon     = 0;
    uint32_t fireCount        = 0;
    bool     navDebugEnabled  = false;
    bool     flashlightOn     = false;
};

// Server -> Engine -> Client
struct EntityStatePOD {
    float   center[3]      = {0.0f, 0.0f, 0.0f};
    float   halfExtents[3] = {16.0f, 16.0f, 16.0f};
    float   yaw            = 0.0f;
    float   color[3]       = {1.0f, 1.0f, 1.0f};
    int32_t entityType     = 0;
    int32_t animState      = 0;
    char animName[64]      = {0};
    char    modelName[256] = {0};
};
