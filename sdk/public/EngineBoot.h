// sdk/public/EngineBoot.h
#pragma once
#include "RetroAPI.h"

class IPlatform;
class IRenderer;
class IPhysics;
class IAudio;
class IFileSystem;
class IConsole;
class IMapLoader;

// C factory functions exported by standalone engine DLLs for launcher dlopen/LoadLibrary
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
    RETRO_API IMapLoader* CreateMapLoader();
    RETRO_API void DestroyMapLoader(IMapLoader* p);
}
