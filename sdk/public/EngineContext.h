// sdk/public/EngineContext.h
#pragma once
#include <cstdint>
#include "RetroAPI.h"

class IPlatform;
class IRenderer;
class IPhysics;
class IAudio;
class IFileSystem;
class IConsole;
class IMapLoader;

static constexpr uint32_t RETRO_ENGINE_ABI_VERSION = 2;

struct EngineContext {
    uint32_t     abiVersion    = RETRO_ENGINE_ABI_VERSION;
    const char*  gameRoot      = nullptr;

    IPlatform*   platform      = nullptr;
    IRenderer*   renderer      = nullptr;
    IPhysics*    physics       = nullptr;
    IAudio*      audio         = nullptr;
    IFileSystem* fs            = nullptr;
    IConsole*    console       = nullptr;
    IMapLoader*  mapLoader     = nullptr;
    void*        entityFactory = nullptr;  // Actually EntityFactory*
};
