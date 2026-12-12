#pragma once
#include "RetroAPI.h"

class IPlatform;
class IRenderer;
class IPhysics;
class IAudio;
class IFileSystem;
class IConsole;
struct EngineContext;

// 每个模块导出的 C 函数，供 launcher 动态调用
extern "C" {
    // libplatform
    RETRO_API IPlatform* CreatePlatform();
    RETRO_API void DestroyPlatform(IPlatform* p);

    // librenderer
    RETRO_API IRenderer* CreateRenderer();
    RETRO_API void DestroyRenderer(IRenderer* p);

    // libphysics
    RETRO_API IPhysics* CreatePhysics();
    RETRO_API void DestroyPhysics(IPhysics* p);

    // libengine
    RETRO_API IAudio* CreateAudio();
    RETRO_API void DestroyAudio(IAudio* p);
    RETRO_API IFileSystem* CreateFileSystem();
    RETRO_API void DestroyFileSystem(IFileSystem* p);
    RETRO_API IConsole* CreateConsole();
    RETRO_API void DestroyConsole(IConsole* p);
    
    // 组装引擎上下文
    RETRO_API EngineContext* CreateEngineContext();
    RETRO_API void DestroyEngineContext(EngineContext* ctx);
}