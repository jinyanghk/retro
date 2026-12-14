#include <iostream>
#include <string>
#include <thread>
#include <chrono>

// 引擎 SDK
#include "EngineContext.h"
#include "IGame.h"
#include "IPlatform.h"
#include "IRenderer.h"
#include "IPhysics.h"
#include "IAudio.h"
#include "IFileSystem.h"
#include "EngineBoot.h"

#ifdef STEAM_BUILD
#include "steam_bridge.h"
#endif

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

// 定义 libgame 导出的函数指针
typedef IGame* (*CreateGameFn)(EngineContext*);
typedef void (*DestroyGameFn)(IGame*);

void* LoadLib(const char* path) {
#ifdef _WIN32
    return (void*)LoadLibraryA(path);
#else
    return dlopen(path, RTLD_LAZY);
#endif
}

void* GetSym(void* handle, const char* name) {
#ifdef _WIN32
    return (void*)GetProcAddress((HMODULE)handle, name);
#else
    return dlsym(handle, name);
#endif
}

void UnloadLib(void* handle) {
#ifdef _WIN32
    FreeLibrary((HMODULE)handle);
#else
    dlclose(handle);
#endif
}

int main(int argc, char* argv[]) {
    std::cout << "=== Retro Engine Launcher ===\n";

#ifdef STEAM_BUILD
    SteamBridge_Init();
#endif

    // 1. 初始化引擎上下文
    EngineContext* ctx = CreateEngineContext();

    // 2. 按严格顺序初始化子系统
    if (!ctx->platform->Init("Retro Engine", 1280, 720)) {
        std::cerr << "Failed to init platform\n";
        return 1;
    }
    if (!ctx->renderer->Init(ctx->platform->GetNativeWindow())) {
        std::cerr << "Failed to init renderer\n";
        return 1;
    }
    if (!ctx->physics->Init()) {
        std::cerr << "Failed to init physics\n";
        return 1;
    }
    //if (!ctx->audio->Init()) {
    //    std::cerr << "Failed to init audio\n";
    //    return 1;
    //}

    // 3. 动态加载 libgame
    // 注意：这里路径根据你的实际 exe 运行目录调整。假设 exe 在 bin/，游戏在 hl2/bin/
    const char* gameDllPath = "../hl2/bin/libgame.dll"; 
    void* gameLib = LoadLib(gameDllPath);
    if (!gameLib) {
        std::cerr << "Failed to load game DLL: " << gameDllPath << "\n";
        return 1;
    }

    auto CreateGame = (CreateGameFn)GetSym(gameLib, "CreateGame");
    auto DestroyGame = (DestroyGameFn)GetSym(gameLib, "DestroyGame");
    if (!CreateGame || !DestroyGame) {
        std::cerr << "Failed to get CreateGame/DestroyGame symbols\n";
        return 1;
    }

    // 4. 创建游戏实例并初始化
    IGame* game = CreateGame(ctx);
    if (!game->Initialize(ctx)) {
        std::cerr << "Failed to initialize game\n";
        return 1;
    }

    // 5. 主循环
    bool running = true;
    PlatformEvent e;
    auto lastTime = std::chrono::high_resolution_clock::now();

    while (running) {
        auto currentTime = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(currentTime - lastTime).count();
        lastTime = currentTime;
        if (dt > 0.1f) dt = 0.1f; // 防止卡顿导致物理爆炸

        // 处理事件
        while (ctx->platform->PollEvent(&e)) {
            if (e.type == PlatformEvent::Quit) {
                running = false;
            }
            game->OnEvent(e);
            ctx->renderer->ProcessImGuiEvent(ctx->platform->GetNativeEvent());
        }

        // 游戏逻辑
        game->Update(dt);

        // 渲染
        int w, h;
        ctx->platform->GetWindowSize(&w, &h);
        ctx->renderer->BeginFrame(w, h);
        game->Render();
        ctx->renderer->EndFrame();
        ctx->platform->SwapBuffers();
    }

    // 6. 清理
    game->Shutdown();
    DestroyGame(game);
    UnloadLib(gameLib);
    DestroyEngineContext(ctx);

#ifdef STEAM_BUILD    
    SteamBridge_Shutdown();
#endif

    std::cout << "=== Engine Shutdown ===\n";
    return 0;
}