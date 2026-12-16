// launcher/main.cpp
#include <iostream>
#include <string>
#include <chrono>
#include <cstring>
#include <filesystem>

// 引擎 SDK
#include "EngineContext.h"
#include "IGame.h"
#include "IPlatform.h"
#include "IRenderer.h"
#include "IPhysics.h"
#include "IAudio.h"
#include "IFileSystem.h"
#include "IConsole.h"
#include "IMapLoader.h"

#ifdef STEAM_BUILD
#include "steam_bridge.h"
#endif

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
    using LibHandle = HMODULE;
    static LibHandle LoadLib(const char* path) { return LoadLibraryA(path); }
    static void* GetSym(LibHandle h, const char* name) { return reinterpret_cast<void*>(GetProcAddress(h, name)); }
    static void UnloadLib(LibHandle h) { if (h) FreeLibrary(h); }
    static const char* LastLibError() { return "LoadLibrary failed"; }
    static constexpr const char* kLibPrefix = "lib";
    static constexpr const char* kLibExt    = ".dll";
#else
    #include <dlfcn.h>
    #ifdef __APPLE__
        #include <mach-o/dyld.h>
        static constexpr const char* kLibPrefix = "lib";
        static constexpr const char* kLibExt    = ".dylib";
    #else
        #include <unistd.h>
        static constexpr const char* kLibPrefix = "lib";
        static constexpr const char* kLibExt    = ".so";
    #endif
    using LibHandle = void*;
    static LibHandle LoadLib(const char* path) {
        void* handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            std::cerr << "[Launcher] dlopen failed (" << path << "): " << dlerror() << "\n";
        }
        return handle;
    }
    static void* GetSym(LibHandle h, const char* name) { return dlsym(h, name); }
    static void UnloadLib(LibHandle h) { if (h) dlclose(h); }
    static const char* LastLibError() { const char* e = dlerror(); return e ? e : "dlopen failed"; }
#endif

namespace fs = std::filesystem;

// 模块工厂函数指针
typedef IPlatform*   (*CreatePlatformFn)();
typedef void         (*DestroyPlatformFn)(IPlatform*);
typedef IRenderer*   (*CreateRendererFn)();
typedef void         (*DestroyRendererFn)(IRenderer*);
typedef IPhysics*    (*CreatePhysicsFn)();
typedef void         (*DestroyPhysicsFn)(IPhysics*);
typedef IAudio*      (*CreateAudioFn)();
typedef void         (*DestroyAudioFn)(IAudio*);
typedef IFileSystem* (*CreateFSFn)();
typedef void         (*DestroyFSFn)(IFileSystem*);
typedef IConsole*    (*CreateConsoleFn)();
typedef void         (*DestroyConsoleFn)(IConsole*);
typedef IMapLoader*  (*CreateMapLoaderFn)();
typedef void         (*DestroyMapLoaderFn)(IMapLoader*);
typedef IGame*       (*CreateGameFn)(EngineContext*);
typedef void         (*DestroyGameFn)(IGame*);

struct EngineModules {
    LibHandle platformLib = nullptr;
    LibHandle rendererLib = nullptr;
    LibHandle physicsLib  = nullptr;
    LibHandle engineLib   = nullptr;
    LibHandle gameLib     = nullptr;

    DestroyPlatformFn  destroyPlatform  = nullptr;
    DestroyRendererFn  destroyRenderer  = nullptr;
    DestroyPhysicsFn   destroyPhysics   = nullptr;
    DestroyAudioFn     destroyAudio     = nullptr;
    DestroyFSFn        destroyFS        = nullptr;
    DestroyConsoleFn   destroyConsole   = nullptr;
    DestroyMapLoaderFn destroyMapLoader = nullptr;
    DestroyGameFn      destroyGame      = nullptr;
};

static fs::path GetExecutableDir() {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) return fs::path(buf).parent_path();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) return fs::weakly_canonical(fs::path(buf)).parent_path();
#else
    char buf[4096];
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) {
        buf[len] = '\0';
        return fs::path(buf).parent_path();
    }
#endif
    return fs::current_path();
}

static LibHandle LoadModuleFromDir(const fs::path& dir, const char* baseName) {
    std::string fileName = std::string(kLibPrefix) + baseName + kLibExt;
    fs::path fullPath = dir / fileName;
    LibHandle h = LoadLib(fullPath.string().c_str());
    if (!h) {
        std::cerr << "[Launcher] Failed to load " << fullPath << ": " << LastLibError() << "\n";
    }
    return h;
}

template <typename T>
static T LoadSymbol(LibHandle h, const char* symName) {
    void* sym = GetSym(h, symName);
    if (!sym) {
        std::cerr << "[Launcher] Missing symbol '" << symName << "': " << LastLibError() << "\n";
    }
    return reinterpret_cast<T>(sym);
}

static void DestroyAll(EngineContext*& ctx, IGame*& game, EngineModules& mods) {
    if (game && mods.destroyGame) {
        mods.destroyGame(game);
        game = nullptr;
    }
    if (ctx) {
        if (ctx->mapLoader && mods.destroyMapLoader) mods.destroyMapLoader(ctx->mapLoader);
        if (ctx->console   && mods.destroyConsole)   mods.destroyConsole(ctx->console);
        if (ctx->audio     && mods.destroyAudio) {
            ctx->audio->Shutdown();
            mods.destroyAudio(ctx->audio);
        }
        if (ctx->fs        && mods.destroyFS) {
            ctx->fs->Shutdown();
            mods.destroyFS(ctx->fs);
        }
        if (ctx->physics   && mods.destroyPhysics) {
            ctx->physics->Shutdown();
            mods.destroyPhysics(ctx->physics);
        }
        if (ctx->renderer  && mods.destroyRenderer) {
            ctx->renderer->Shutdown();
            mods.destroyRenderer(ctx->renderer);
        }
        if (ctx->platform  && mods.destroyPlatform) {
            ctx->platform->Shutdown();
            mods.destroyPlatform(ctx->platform);
        }
        delete ctx;
        ctx = nullptr;
    }

    // Strict reverse load order after all C++ instances are destroyed
    UnloadLib(mods.gameLib);
    UnloadLib(mods.engineLib);
    UnloadLib(mods.physicsLib);
    UnloadLib(mods.rendererLib);
    UnloadLib(mods.platformLib);
}

int main(int argc, char* argv[]) {
    std::cout << "=== Retro Engine Launcher ===\n";

    // 1. 解析 -game 与渲染后端参数 (-gl / -vk)
    std::string gameName = "hl2"; // 默认游戏
    std::string rendererModule = "renderer_gl"; // 默认 OpenGL 后端
    GraphicsAPI graphicsAPI    = GraphicsAPI::OpenGL;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-game") == 0 && i + 1 < argc) {
            gameName = argv[++i];
        } else if (std::strcmp(argv[i], "-vk") == 0 || std::strcmp(argv[i], "-vulkan") == 0) {
            rendererModule = "renderer_vk";
            graphicsAPI    = GraphicsAPI::Vulkan;
        } else if (std::strcmp(argv[i], "-gl") == 0 || std::strcmp(argv[i], "-opengl") == 0) {
            rendererModule = "renderer_gl";
            graphicsAPI    = GraphicsAPI::OpenGL;
        }
    }
    std::cout << "[Launcher] Game: " << gameName
              << " | Renderer: " << rendererModule << "\n";

    // 2. 拼出 bin/ 目录与游戏根目录
    fs::path binDir = GetExecutableDir();
    fs::path rootDir = binDir.parent_path();
    fs::path gameRootPath = fs::weakly_canonical(rootDir / gameName);
    std::string gameRoot = gameRootPath.string() + "/";
    fs::path gameBinDir = gameRootPath / "bin";

#ifdef _WIN32
    SetDllDirectoryA(binDir.string().c_str());
#endif

    // 3. 动态加载所有独立引擎模块并创建 EngineContext
    EngineModules mods{};
    mods.platformLib = LoadModuleFromDir(binDir, "platform");
    mods.rendererLib = LoadModuleFromDir(binDir, rendererModule.c_str());
    mods.physicsLib  = LoadModuleFromDir(binDir, "physics");
    mods.engineLib   = LoadModuleFromDir(binDir, "engine");

    if (!mods.platformLib || !mods.rendererLib || !mods.physicsLib || !mods.engineLib) {
        EngineContext* nullCtx = nullptr;
        IGame* nullGame = nullptr;
        DestroyAll(nullCtx, nullGame, mods);
        return 1;
    }

    auto createPlatform   = LoadSymbol<CreatePlatformFn>(mods.platformLib, "CreatePlatform");
    mods.destroyPlatform  = LoadSymbol<DestroyPlatformFn>(mods.platformLib, "DestroyPlatform");
    auto createRenderer   = LoadSymbol<CreateRendererFn>(mods.rendererLib, "CreateRenderer");
    mods.destroyRenderer  = LoadSymbol<DestroyRendererFn>(mods.rendererLib, "DestroyRenderer");
    auto createPhysics    = LoadSymbol<CreatePhysicsFn>(mods.physicsLib, "CreatePhysics");
    mods.destroyPhysics   = LoadSymbol<DestroyPhysicsFn>(mods.physicsLib, "DestroyPhysics");
    auto createAudio      = LoadSymbol<CreateAudioFn>(mods.engineLib, "CreateAudio");
    mods.destroyAudio     = LoadSymbol<DestroyAudioFn>(mods.engineLib, "DestroyAudio");
    auto createFS         = LoadSymbol<CreateFSFn>(mods.engineLib, "CreateFileSystem");
    mods.destroyFS        = LoadSymbol<DestroyFSFn>(mods.engineLib, "DestroyFileSystem");
    auto createConsole    = LoadSymbol<CreateConsoleFn>(mods.engineLib, "CreateConsole");
    mods.destroyConsole   = LoadSymbol<DestroyConsoleFn>(mods.engineLib, "DestroyConsole");
    auto createMapLoader  = LoadSymbol<CreateMapLoaderFn>(mods.engineLib, "CreateMapLoader");
    mods.destroyMapLoader = LoadSymbol<DestroyMapLoaderFn>(mods.engineLib, "DestroyMapLoader");

    if (!createPlatform || !mods.destroyPlatform ||
        !createRenderer || !mods.destroyRenderer ||
        !createPhysics  || !mods.destroyPhysics ||
        !createAudio    || !mods.destroyAudio ||
        !createFS       || !mods.destroyFS ||
        !createConsole  || !mods.destroyConsole ||
        !createMapLoader || !mods.destroyMapLoader) {
        EngineContext* nullCtx = nullptr;
        IGame* nullGame = nullptr;
        DestroyAll(nullCtx, nullGame, mods);
        return 1;
    }

    EngineContext* ctx = new EngineContext();
    ctx->abiVersion = RETRO_ENGINE_ABI_VERSION;
    ctx->gameRoot   = gameRoot.c_str();
    ctx->platform   = createPlatform();
    ctx->renderer   = createRenderer();
    ctx->physics    = createPhysics();
    ctx->audio      = createAudio();
    ctx->fs         = createFS();
    ctx->console    = createConsole();
    ctx->mapLoader  = createMapLoader();

    IGame* game = nullptr;

    // 4. 把 gameRoot 告诉所有子系统
    ctx->fs->Init(gameRoot.c_str());
    ctx->mapLoader->SetFileSystem(ctx->fs);
    ctx->renderer->SetGameRoot(gameRoot.c_str());
    ctx->audio->Init(gameRoot.c_str());
    ctx->renderer->SetConsole(ctx->console);

#ifdef STEAM_BUILD
    SteamBridge_Init();
#endif

    // 5. 按严格顺序初始化子系统
    if (!ctx->platform->Init("Retro Engine", 1280, 720, graphicsAPI)) {
        std::cerr << "Failed to init platform\n";
        DestroyAll(ctx, game, mods);
        return 1;
    }
    if (!ctx->renderer->Init(ctx->platform->GetNativeWindow())) {
        std::cerr << "Failed to init renderer\n";
        DestroyAll(ctx, game, mods);
        return 1;
    }
    if (!ctx->physics->Init()) {
        std::cerr << "Failed to init physics\n";
        DestroyAll(ctx, game, mods);
        return 1;
    }

    // 6. 动态加载 libgame
    mods.gameLib = LoadModuleFromDir(gameBinDir, "game");
    if (!mods.gameLib) {
        std::cerr << "Failed to load game DLL from: " << gameBinDir << "\n";
        DestroyAll(ctx, game, mods);
        return 1;
    }

    auto createGame  = LoadSymbol<CreateGameFn>(mods.gameLib, "CreateGame");
    mods.destroyGame = LoadSymbol<DestroyGameFn>(mods.gameLib, "DestroyGame");
    if (!createGame || !mods.destroyGame) {
        std::cerr << "Failed to get CreateGame/DestroyGame symbols\n";
        DestroyAll(ctx, game, mods);
        return 1;
    }

    // 7. 创建游戏实例并初始化
    game = createGame(ctx);
    if (!game || !game->Initialize(ctx)) {
        std::cerr << "Failed to initialize game\n";
        DestroyAll(ctx, game, mods);
        return 1;
    }

    // 8. 主循环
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

    // 9. 清理
    game->Shutdown();
    DestroyAll(ctx, game, mods);

#ifdef STEAM_BUILD
    SteamBridge_Shutdown();
#endif

    std::cout << "=== Engine Shutdown ===\n";
    return 0;
}
