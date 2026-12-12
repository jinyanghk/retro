#include "EngineContext.h"
#include "EngineBoot.h"

// 👇 必须 include 具体接口，才能调用 Shutdown 和销毁
#include "IPlatform.h"
#include "IRenderer.h"
#include "IPhysics.h"
#include "IAudio.h"
#include "IFileSystem.h"
#include "IConsole.h"

// 实现组装逻辑
EngineContext* CreateEngineContext() {
    EngineContext* ctx = new EngineContext();
    ctx->platform   = CreatePlatform();
    ctx->renderer   = CreateRenderer();
    ctx->physics    = CreatePhysics();
    ctx->audio      = CreateAudio();
    ctx->fs         = CreateFileSystem();
    ctx->console    = CreateConsole();
    return ctx;
}

void DestroyEngineContext(EngineContext* ctx) {
    if (!ctx) return;
    if (ctx->platform) { ctx->platform->Shutdown(); DestroyPlatform(ctx->platform); }
    if (ctx->renderer) { ctx->renderer->Shutdown(); DestroyRenderer(ctx->renderer); }
    if (ctx->physics)  { ctx->physics->Shutdown();  DestroyPhysics(ctx->physics); }
    if (ctx->audio)    { ctx->audio->Shutdown();    DestroyAudio(ctx->audio); }
    if (ctx->fs)       { ctx->fs->Shutdown();       DestroyFileSystem(ctx->fs); }
    if (ctx->console)  { DestroyConsole(ctx->console); }
    delete ctx;
}