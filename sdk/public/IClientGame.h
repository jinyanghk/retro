#pragma once
#include "EngineContext.h"
#include "IPlatform.h"
#include "NetworkSnapshotPOD.h"
#include "MapData.h"
#include "IRenderer.h"
#include <cstdint>

class IClientGame {
public:
    virtual ~IClientGame() = default;

    virtual bool Initialize(EngineContext* ctx) = 0;
    virtual void Shutdown() = 0;

    // Handles local UI/console/menu/weapon-bind events
    virtual void OnEvent(const PlatformEvent& event) = 0;

    // Reads mouse/keyboard into a deterministic PlayerInputCmd
    virtual void SampleInput(float dt, PlayerInputCmd* outCmd) = 0;

    // Receives authoritative server snapshot
    virtual void OnServerSnapshot(const PlayerStatePOD& player,
                                  const EntityStatePOD* entities, uint32_t entityCount,
                                  const DebugLine* debugLines, uint32_t debugLineCount,
                                  const DynamicLightPOD* lights = nullptr, uint32_t lightCount = 0) = 0;

    // Steps client-only timers (viewmodel recoil, weapon switch cooldown)
    virtual void ClientTick(float dt) = 0;

    // Submits map (if version changed), camera, entities, debug lines, and HUD to IRenderer
    virtual void Render(const MapData* mapData, uint32_t mapVersion) = 0;
};

extern "C" {
    RETRO_API IClientGame* CreateClientGame(EngineContext* ctx);
    RETRO_API void DestroyClientGame(IClientGame* game);
}
