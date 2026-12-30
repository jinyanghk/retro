#pragma once
#include "EngineContext.h"
#include "NetworkSnapshotPOD.h"
#include "MapData.h"
#include "IRenderer.h"
#include <cstdint>

class IServerGame {
public:
    virtual ~IServerGame() = default;

    virtual bool Initialize(EngineContext* ctx) = 0;
    virtual bool LoadMap(const char* mapName) = 0;
    virtual void Shutdown() = 0;

    // Steps authoritative simulation (player physics, World::Update, Physics::Step, FireHitscan)
    virtual void ServerTick(float dt, const PlayerInputCmd& cmd) = 0;

    // Provides MapData to client once when map loads (for renderer->SubmitMap)
    virtual const MapData* GetLoadedMapData(uint32_t* outMapVersion) const = 0;

    // Exports state snapshots for client presentation
    virtual void GetPlayerState(PlayerStatePOD* outPlayer) const = 0;
    virtual uint32_t BuildEntitySnapshot(EntityStatePOD* outEntities, uint32_t maxEntities) const = 0;
    virtual uint32_t BuildDebugLines(DebugLine* outLines, uint32_t maxLines) const = 0;
    virtual uint32_t BuildDynamicLights(DynamicLightPOD* outLights, uint32_t maxLights) const = 0;
};

extern "C" {
    RETRO_API IServerGame* CreateServerGame(EngineContext* ctx);
    RETRO_API void DestroyServerGame(IServerGame* game);
}
