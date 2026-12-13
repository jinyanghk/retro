#pragma once
#include "RetroAPI.h"

// 前向声明，全部是接口指针，不暴露实现
class IPlatform;
class IRenderer;
class IPhysics;
class IAudio;
class IFileSystem;
class IConsole;

// EntityFactory 在 sdk/game/EntityFactory.h 里，这里只存 void*
// libbase 负责把它转回 EntityFactory*
struct EngineContext {
    IPlatform*   platform   = nullptr;
    IRenderer*   renderer   = nullptr;
    IPhysics*    physics    = nullptr;
    IAudio*      audio      = nullptr;
    IFileSystem* fs         = nullptr;
    IConsole*    console    = nullptr;
    void*        entityFactory = nullptr;  // 实际是 EntityFactory*
};