// launcher/main.cpp
#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <cstring>
#include <filesystem>

// 引擎 SDK
#include "EngineContext.h"
#include "IServerGame.h"
#include "IClientGame.h"
#include "IPlatform.h"
#include "IRenderer.h"
#include "IPhysics.h"
#include "IAudio.h"
#include "IFileSystem.h"
#include "IConsole.h"
#include "IMapLoader.h"
#include "NetSocket.h"
#include <memory>

#ifdef STEAM_BUILD
#include "steam_bridge.h"
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
using LibHandle = HMODULE;
static LibHandle LoadLib(const char *path) { return LoadLibraryA(path); }
static void *GetSym(LibHandle h, const char *name) { return reinterpret_cast<void *>(GetProcAddress(h, name)); }
static void UnloadLib(LibHandle h)
{
    if (h)
        FreeLibrary(h);
}
static const char *LastLibError() { return "LoadLibrary failed"; }
static constexpr const char *kLibPrefix = "lib";
static constexpr const char *kLibExt = ".dll";
#else
#include <dlfcn.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
static constexpr const char *kLibPrefix = "lib";
static constexpr const char *kLibExt = ".dylib";
#else
#include <unistd.h>
static constexpr const char *kLibPrefix = "lib";
static constexpr const char *kLibExt = ".so";
#endif
using LibHandle = void *;
static LibHandle LoadLib(const char *path)
{
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!handle)
    {
        std::cerr << "[Launcher] dlopen failed (" << path << "): " << dlerror() << "\n";
    }
    return handle;
}
static void *GetSym(LibHandle h, const char *name) { return dlsym(h, name); }
static void UnloadLib(LibHandle h)
{
    if (h)
        dlclose(h);
}
static const char *LastLibError()
{
    const char *e = dlerror();
    return e ? e : "dlopen failed";
}
#endif

namespace fs = std::filesystem;

// 模块工厂函数指针
typedef IPlatform *(*CreatePlatformFn)();
typedef void (*DestroyPlatformFn)(IPlatform *);
typedef IRenderer *(*CreateRendererFn)();
typedef void (*DestroyRendererFn)(IRenderer *);
typedef IPhysics *(*CreatePhysicsFn)();
typedef void (*DestroyPhysicsFn)(IPhysics *);
typedef IAudio *(*CreateAudioFn)();
typedef void (*DestroyAudioFn)(IAudio *);
typedef IFileSystem *(*CreateFSFn)();
typedef void (*DestroyFSFn)(IFileSystem *);
typedef IConsole *(*CreateConsoleFn)();
typedef void (*DestroyConsoleFn)(IConsole *);
typedef IMapLoader *(*CreateMapLoaderFn)();
typedef void (*DestroyMapLoaderFn)(IMapLoader *);
typedef IServerGame *(*CreateServerGameFn)(EngineContext *);
typedef void (*DestroyServerGameFn)(IServerGame *);
typedef IClientGame *(*CreateClientGameFn)(EngineContext *);
typedef void (*DestroyClientGameFn)(IClientGame *);

struct EngineModules
{
    LibHandle platformLib = nullptr;
    LibHandle rendererLib = nullptr;
    LibHandle physicsLib = nullptr;
    LibHandle engineLib = nullptr;
    LibHandle serverLib = nullptr;
    LibHandle clientLib = nullptr;

    DestroyPlatformFn destroyPlatform = nullptr;
    DestroyRendererFn destroyRenderer = nullptr;
    DestroyPhysicsFn destroyPhysics = nullptr;
    DestroyAudioFn destroyAudio = nullptr;
    DestroyFSFn destroyFS = nullptr;
    DestroyConsoleFn destroyConsole = nullptr;
    DestroyMapLoaderFn destroyMapLoader = nullptr;
    DestroyServerGameFn destroyServerGame = nullptr;
    DestroyClientGameFn destroyClientGame = nullptr;
};

static fs::path GetExecutableDir()
{
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH)
        return fs::path(buf).parent_path();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0)
        return fs::weakly_canonical(fs::path(buf)).parent_path();
#else
    char buf[4096];
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0)
    {
        buf[len] = '\0';
        return fs::path(buf).parent_path();
    }
#endif
    return fs::current_path();
}

static LibHandle LoadModuleFromDir(const fs::path &dir, const char *baseName)
{
    std::string fileName = std::string(kLibPrefix) + baseName + kLibExt;
    fs::path fullPath = dir / fileName;
    LibHandle h = LoadLib(fullPath.string().c_str());
    if (!h)
    {
        std::cerr << "[Launcher] Failed to load " << fullPath << ": " << LastLibError() << "\n";
    }
    return h;
}

template <typename T>
static T LoadSymbol(LibHandle h, const char *symName)
{
    void *sym = GetSym(h, symName);
    if (!sym)
    {
        std::cerr << "[Launcher] Missing symbol '" << symName << "': " << LastLibError() << "\n";
    }
    return reinterpret_cast<T>(sym);
}

static void DestroyAll(EngineContext *&ctx, IServerGame *&serverGame, IClientGame *&clientGame, EngineModules &mods)
{
    if (clientGame && mods.destroyClientGame)
    {
        mods.destroyClientGame(clientGame);
        clientGame = nullptr;
    }
    if (serverGame && mods.destroyServerGame)
    {
        mods.destroyServerGame(serverGame);
        serverGame = nullptr;
    }
    if (ctx)
    {
        if (ctx->mapLoader && mods.destroyMapLoader)
            mods.destroyMapLoader(ctx->mapLoader);
        if (ctx->console && mods.destroyConsole)
            mods.destroyConsole(ctx->console);
        if (ctx->audio && mods.destroyAudio)
        {
            ctx->audio->Shutdown();
            mods.destroyAudio(ctx->audio);
        }
        if (ctx->fs && mods.destroyFS)
        {
            ctx->fs->Shutdown();
            mods.destroyFS(ctx->fs);
        }
        if (ctx->physics && mods.destroyPhysics)
        {
            ctx->physics->Shutdown();
            mods.destroyPhysics(ctx->physics);
        }
        if (ctx->renderer && mods.destroyRenderer)
        {
            ctx->renderer->Shutdown();
            mods.destroyRenderer(ctx->renderer);
        }
        if (ctx->platform && mods.destroyPlatform)
        {
            ctx->platform->Shutdown();
            mods.destroyPlatform(ctx->platform);
        }
        delete ctx;
        ctx = nullptr;
    }

    // Strict reverse load order after all C++ instances are destroyed
    UnloadLib(mods.clientLib);
    UnloadLib(mods.serverLib);
    UnloadLib(mods.engineLib);
    UnloadLib(mods.physicsLib);
    UnloadLib(mods.rendererLib);
    UnloadLib(mods.platformLib);
}

int main(int argc, char *argv[])
{
    std::cout << "=== Retro Engine Launcher ===\n";

    // 1. 解析 -game 与渲染后端参数 (-gl / -vk)
    std::string gameName = "hl2";               // 默认游戏
    std::string mapName = "d1_town_01";         // 默认地图
    std::string rendererModule = "renderer_gl"; // 默认 OpenGL 后端
    GraphicsAPI graphicsAPI = GraphicsAPI::OpenGL;

    std::string connectAddr;
    uint16_t connectPort = 27015;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-game") == 0 && i + 1 < argc) {
            gameName = argv[++i];
        } else if (std::strcmp(argv[i], "+map") == 0 && i + 1 < argc) {
            mapName = argv[++i];
        } else if (std::strcmp(argv[i], "-vk") == 0 || std::strcmp(argv[i], "-vulkan") == 0) {
            rendererModule = "renderer_vk";
            graphicsAPI    = GraphicsAPI::Vulkan;
        } else if (std::strcmp(argv[i], "-gl") == 0 || std::strcmp(argv[i], "-opengl") == 0) {
            rendererModule = "renderer_gl";
            graphicsAPI    = GraphicsAPI::OpenGL;
        } else if (std::strcmp(argv[i], "-dx11") == 0 || std::strcmp(argv[i], "-directx") == 0) {
            rendererModule = "renderer_dx11";
            graphicsAPI    = GraphicsAPI::DirectX11;
        } else if (std::strcmp(argv[i], "-metal") == 0) {
            rendererModule = "renderer_metal";
            graphicsAPI    = GraphicsAPI::Metal;
        } else if (std::strcmp(argv[i], "-connect") == 0 && i + 1 < argc) {
            connectAddr = argv[++i];
            size_t colon = connectAddr.find(':');
            if (colon != std::string::npos) {
                connectPort = static_cast<uint16_t>(std::atoi(connectAddr.substr(colon + 1).c_str()));
                connectAddr = connectAddr.substr(0, colon);
            }
        }
    }
    std::cout << "[Launcher] Game: " << gameName
              << " | Renderer: " << rendererModule
              << " | Map: " << mapName << "\n";

    // 2. 拼出 bin/ 目录与游戏根目录
    fs::path rootDir = GetExecutableDir();
    fs::path binDir = rootDir / "bin";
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
    mods.physicsLib = LoadModuleFromDir(binDir, "physics");
    mods.engineLib = LoadModuleFromDir(binDir, "engine");

    if (!mods.platformLib || !mods.rendererLib || !mods.physicsLib || !mods.engineLib)
    {
        EngineContext *nullCtx = nullptr;
        IServerGame *nullServer = nullptr;
        IClientGame *nullClient = nullptr;
        DestroyAll(nullCtx, nullServer, nullClient, mods);
        return 1;
    }

    auto createPlatform = LoadSymbol<CreatePlatformFn>(mods.platformLib, "CreatePlatform");
    mods.destroyPlatform = LoadSymbol<DestroyPlatformFn>(mods.platformLib, "DestroyPlatform");
    auto createRenderer = LoadSymbol<CreateRendererFn>(mods.rendererLib, "CreateRenderer");
    mods.destroyRenderer = LoadSymbol<DestroyRendererFn>(mods.rendererLib, "DestroyRenderer");
    auto createPhysics = LoadSymbol<CreatePhysicsFn>(mods.physicsLib, "CreatePhysics");
    mods.destroyPhysics = LoadSymbol<DestroyPhysicsFn>(mods.physicsLib, "DestroyPhysics");
    auto createAudio = LoadSymbol<CreateAudioFn>(mods.engineLib, "CreateAudio");
    mods.destroyAudio = LoadSymbol<DestroyAudioFn>(mods.engineLib, "DestroyAudio");
    auto createFS = LoadSymbol<CreateFSFn>(mods.engineLib, "CreateFileSystem");
    mods.destroyFS = LoadSymbol<DestroyFSFn>(mods.engineLib, "DestroyFileSystem");
    auto createConsole = LoadSymbol<CreateConsoleFn>(mods.engineLib, "CreateConsole");
    mods.destroyConsole = LoadSymbol<DestroyConsoleFn>(mods.engineLib, "DestroyConsole");
    auto createMapLoader = LoadSymbol<CreateMapLoaderFn>(mods.engineLib, "CreateMapLoader");
    mods.destroyMapLoader = LoadSymbol<DestroyMapLoaderFn>(mods.engineLib, "DestroyMapLoader");

    if (!createPlatform || !mods.destroyPlatform ||
        !createRenderer || !mods.destroyRenderer ||
        !createPhysics || !mods.destroyPhysics ||
        !createAudio || !mods.destroyAudio ||
        !createFS || !mods.destroyFS ||
        !createConsole || !mods.destroyConsole ||
        !createMapLoader || !mods.destroyMapLoader)
    {
        EngineContext *nullCtx = nullptr;
        IServerGame *nullServer = nullptr;
        IClientGame *nullClient = nullptr;
        DestroyAll(nullCtx, nullServer, nullClient, mods);
        return 1;
    }
    EngineContext *ctx = new EngineContext();
    ctx->abiVersion = RETRO_ENGINE_ABI_VERSION;
    ctx->gameRoot = gameRoot.c_str();
    ctx->platform = createPlatform();
    ctx->renderer = createRenderer();
    ctx->physics = createPhysics();
    ctx->audio = createAudio();
    ctx->fs = createFS();
    ctx->console = createConsole();
    ctx->mapLoader = createMapLoader();
    IServerGame *serverGame = nullptr;
    IClientGame *clientGame = nullptr;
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
    if (!ctx->platform->Init("Retro Engine", 1280, 720, graphicsAPI))
    {
        std::cerr << "Failed to init platform\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }
    if (!ctx->renderer->Init(ctx->platform->GetNativeWindow()))
    {
        std::cerr << "Failed to init renderer\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }
    if (!ctx->physics->Init())
    {
        std::cerr << "Failed to init physics\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }
    // 6. 动态加载 libserver 与 libclient
    mods.serverLib = LoadModuleFromDir(gameBinDir, "server");
    mods.clientLib = LoadModuleFromDir(gameBinDir, "client");
    if (!mods.serverLib || !mods.clientLib)
    {
        std::cerr << "Failed to load server/client DLLs from: " << gameBinDir << "\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }
    auto createServerGame = LoadSymbol<CreateServerGameFn>(mods.serverLib, "CreateServerGame");
    mods.destroyServerGame = LoadSymbol<DestroyServerGameFn>(mods.serverLib, "DestroyServerGame");
    auto createClientGame = LoadSymbol<CreateClientGameFn>(mods.clientLib, "CreateClientGame");
    mods.destroyClientGame = LoadSymbol<DestroyClientGameFn>(mods.clientLib, "DestroyClientGame");
    if (!createServerGame || !mods.destroyServerGame || !createClientGame || !mods.destroyClientGame)
    {
        std::cerr << "Failed to get CreateServerGame/CreateClientGame symbols\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }

    // 7. 创建服务端与客户端游戏实例并初始化
    serverGame = createServerGame(ctx);
    clientGame = createClientGame(ctx);
    if (!serverGame || !serverGame->Initialize(ctx) ||
        !clientGame || !clientGame->Initialize(ctx))
    {
        std::cerr << "Failed to initialize server/client game\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }

    bool isRemoteClient = !connectAddr.empty();
    if (!isRemoteClient && !serverGame->LoadMap(mapName.c_str()))
    {
        std::cerr << "Failed to load map: " << mapName << "\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }


    // 8. 主循环 (Source-style loopback: Client Input -> Server Tick -> Snapshot -> Client Render)
    bool running = true;
    PlatformEvent e;
    auto lastTime = std::chrono::high_resolution_clock::now();

    std::vector<EntityStatePOD> entitySnapshot(2048);
    std::vector<DebugLine> debugLines(8192);

    UdpSocket clientSock;
    NetAddress serverNetAddr{};
    auto recvSnapPkt = std::make_unique<NetSnapshotPacket>();

    if (isRemoteClient) {
        UdpSocket::InitSubsystem();
        clientSock.Open(0);
        serverNetAddr = UdpSocket::MakeAddress(connectAddr.c_str(), connectPort);
        std::cout << "[Launcher] Connecting to remote server " << connectAddr << ":" << connectPort << "...\n";
    }

    while (running)
    {
        auto currentTime = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(currentTime - lastTime).count();
        lastTime = currentTime;
        if (dt > 0.1f)
            dt = 0.1f; // 防止卡顿导致物理爆炸
        // 处理平台事件
        while (ctx->platform->PollEvent(&e))
        {
            if (e.type == PlatformEvent::Quit)
            {
                running = false;
            }
            clientGame->OnEvent(e);
            ctx->renderer->ProcessImGuiEvent(ctx->platform->GetNativeEvent());
        }

        // 客户端采样输入 -> 服务端权威模拟
        PlayerInputCmd cmd{};
        clientGame->SampleInput(dt, &cmd);

        if (isRemoteClient) {
            // Send input packet to srcds
            NetCmdPacket pkt{};
            pkt.cmd = cmd;
            clientSock.SendTo(&pkt, sizeof(pkt), serverNetAddr);

            // Drain latest server snapshot packet
            int bytes = 0;
            while ((bytes = clientSock.RecvFrom(recvSnapPkt.get(), sizeof(NetSnapshotPacket))) > 0) {
                if (bytes >= static_cast<int>(offsetof(NetSnapshotPacket, entities)) &&
                    recvSnapPkt->magic == kNetMagic &&
                    recvSnapPkt->type == PKT_SERVER_SNAPSHOT) {
                    clientGame->OnServerSnapshot(
                        recvSnapPkt->player,
                        recvSnapPkt->entities,
                        recvSnapPkt->entityCount,
                        nullptr, 0
                    );
                }
            }
            clientGame->ClientTick(dt);
        } else {
            // Local single-player loopback
            serverGame->ServerTick(dt, cmd);

            PlayerStatePOD playerState{};
            serverGame->GetPlayerState(&playerState);

            uint32_t entCount = serverGame->BuildEntitySnapshot(
                entitySnapshot.data(), static_cast<uint32_t>(entitySnapshot.size()));
            uint32_t lineCount = serverGame->BuildDebugLines(
                debugLines.data(), static_cast<uint32_t>(debugLines.size()));

            clientGame->OnServerSnapshot(playerState, entitySnapshot.data(), entCount, debugLines.data(), lineCount);
            clientGame->ClientTick(dt);
        }

        // 渲染
        uint32_t mapVer = 0;
        const MapData *mapData = serverGame->GetLoadedMapData(&mapVer);
        int w, h;
        ctx->platform->GetWindowSize(&w, &h);
        ctx->renderer->BeginFrame(w, h);
        clientGame->Render(mapData, mapVer);
        ctx->renderer->EndFrame();
        ctx->platform->SwapBuffers();
#ifdef STEAM_BUILD
        SteamBridge_Update();
#endif
    }
    // 9. 清理
    clientGame->Shutdown();
    serverGame->Shutdown();
    DestroyAll(ctx, serverGame, clientGame, mods);
#ifdef STEAM_BUILD
    SteamBridge_Shutdown();
#endif
    std::cout << "=== Engine Shutdown ===\n";
    return 0;
}