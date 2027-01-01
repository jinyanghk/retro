// launcher/main.cpp
#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <memory>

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
#include "version.h"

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

// 工具模块入口函数指针
typedef int (*RunEditorFn)(int argc, char **argv);
typedef int (*RunCompilerFn)(int argc, char **argv);
typedef int (*RunDedicatedServerFn)(int argc, char **argv);

// 引擎模块工厂函数指针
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

enum class LaunchMode
{
    None,
    Game,
    Editor,
    Compiler,
    Dedicated
};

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

static void PrintVersion()
{
    std::cout << "Retro Engine | " << Version::GIT_BRANCH
              << " | " << Version::GIT_HASH
              << " | " << Version::CMAKE_BUILD_TYPE << "\n";
}

static void PrintHelp()
{
    std::cout <<
        R"(Usage: retro [MODE] [OPTIONS]

Top-Level Modes (mutually exclusive, defaults to -game):
  -game                 Launch the game client / listen server (default)
  -editor               Launch the OpenGL map editor (libeditor)
  -compiler             Launch the BVH map compiler (libcompiler)
  -dedicated            Launch the headless dedicated server (libdedicated)  
  -h, --help            Show this help message and exit
  -v, --version         Show build version info and exit

Game Options (-game):
  -mod <dir>            Game/mod directory to load (default: hl2)
  -gl | -vk | -dx11 | -metal
                        Select graphics API backend (default: -gl)
  -w, -width <px>       Window width (default: 1280)
  -height <px>          Window height (default: 720)
  -window, -sw          Run in windowed mode
  -fullscreen, -full    Run in fullscreen mode
  -noborder             Run in borderless windowed mode
  -console              Open developer console on startup
  -dev                  Enable developer mode & verbose logs
  -novid                Skip startup intro
  -nosound              Disable audio system
  -connect <ip[:port]>  Connect to remote dedicated server (default port: 27015)
  +<cmd> [arg]          Execute console command on startup (e.g. +map d1_town_01)

Editor Options (-editor):
  -mod <dir>            Game/mod directory for materials/assets (default: hl2)
  -map <name>           Initial map name to load (default: test_map)

Compiler Options (-compiler):
  -mod <dir>            Game/mod directory (default: hl2)
  -m, --map <name>      Map name (reads <mod>/maps/<name>.json, writes .bvh)
  -n, --nav             Build AI navigation node graph
  -b, --bake            Bake vertex lightmaps
  -i <file.json>        Optional explicit input JSON path override
  -o <file.bvh>         Optional explicit output BVH path override

Dedicated Server Options (-dedicated):
  -mod <dir>            Game/mod directory to load (default: hl2)
  +map <name>           Initial map name to load (default: d1_town_01)
  -port <port>          UDP listening port (default: 27015)
  -tickrate <hz>        Server simulation tick rate (default: 66)

Examples:
  retro -game -mod hl2 -vk +map d1_town_01
  retro -editor -mod hl2 -map d1_town_01
  retro -compiler -n -b -mod hl2 -m d1_town_01
  retro -dedicated -mod hl2 +map d1_town_01 -port 27015
)";
}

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

static void ExecuteConsoleCommand(IConsole *console, const std::string &cmdLine)
{
    if (!console || cmdLine.empty())
        return;
    for (char c : cmdLine)
    {
        console->AddInputChar(c);
    }
    console->SubmitInput();
}

static int RunGameMode(int argc, char **argv, const fs::path &rootDir, const fs::path &binDir)
{
    std::cout << "=== Retro Engine Launcher ===\n";

    std::string modName = "hl2";
    std::string mapName = "d1_town_01";
    std::string rendererModule = "renderer_gl";
    GraphicsAPI graphicsAPI = GraphicsAPI::OpenGL;
    WindowMode windowMode = WindowMode::Windowed;
    int winWidth = 1280;
    int winHeight = 720;
    bool openConsole = false;
    bool devMode = false;
    bool noVid = false;
    bool noSound = false;

    std::string connectAddr;
    uint16_t connectPort = 27015;
    std::vector<std::string> startupCommands;

    for (int i = 1; i < argc; ++i)
    {
        const char *arg = argv[i];
        if (std::strcmp(arg, "-mod") == 0 && i + 1 < argc)
        {
            modName = argv[++i];
        }
        else if (std::strcmp(arg, "+map") == 0 && i + 1 < argc)
        {
            mapName = argv[++i];
        }
        else if (std::strcmp(arg, "-vk") == 0 || std::strcmp(arg, "-vulkan") == 0)
        {
            rendererModule = "renderer_vk";
            graphicsAPI = GraphicsAPI::Vulkan;
        }
        else if (std::strcmp(arg, "-gl") == 0 || std::strcmp(arg, "-opengl") == 0)
        {
            rendererModule = "renderer_gl";
            graphicsAPI = GraphicsAPI::OpenGL;
        }
        else if (std::strcmp(arg, "-dx11") == 0 || std::strcmp(arg, "-directx") == 0)
        {
            rendererModule = "renderer_dx11";
            graphicsAPI = GraphicsAPI::DirectX11;
        }
        else if (std::strcmp(arg, "-metal") == 0)
        {
            rendererModule = "renderer_metal";
            graphicsAPI = GraphicsAPI::Metal;
        }
        else if ((std::strcmp(arg, "-w") == 0 || std::strcmp(arg, "-width") == 0) && i + 1 < argc)
        {
            winWidth = std::max(320, std::atoi(argv[++i]));
        }
        else if (std::strcmp(arg, "-height") == 0 && i + 1 < argc)
        {
            winHeight = std::max(240, std::atoi(argv[++i]));
        }
        else if (std::strcmp(arg, "-window") == 0 || std::strcmp(arg, "-sw") == 0)
        {
            windowMode = WindowMode::Windowed;
        }
        else if (std::strcmp(arg, "-fullscreen") == 0 || std::strcmp(arg, "-full") == 0)
        {
            windowMode = WindowMode::Fullscreen;
        }
        else if (std::strcmp(arg, "-noborder") == 0)
        {
            windowMode = WindowMode::Borderless;
        }
        else if (std::strcmp(arg, "-console") == 0)
        {
            openConsole = true;
        }
        else if (std::strcmp(arg, "-dev") == 0)
        {
            devMode = true;
        }
        else if (std::strcmp(arg, "-novid") == 0)
        {
            noVid = true;
        }
        else if (std::strcmp(arg, "-nosound") == 0)
        {
            noSound = true;
        }
        else if (std::strcmp(arg, "-connect") == 0 && i + 1 < argc)
        {
            connectAddr = argv[++i];
            size_t colon = connectAddr.find(':');
            if (colon != std::string::npos)
            {
                connectPort = static_cast<uint16_t>(std::atoi(connectAddr.substr(colon + 1).c_str()));
                connectAddr = connectAddr.substr(0, colon);
            }
        }
        else if (arg[0] == '+' && arg[1] != '\0')
        {
            std::string cmd = arg + 1;
            if (i + 1 < argc && argv[i + 1][0] != '-' && argv[i + 1][0] != '+')
            {
                cmd += " ";
                cmd += argv[++i];
            }
            startupCommands.push_back(std::move(cmd));
        }
    }
    (void)noVid; // Reserved for intro playback skip
    std::cout << "[Launcher] Mod: " << modName
              << " | Renderer: " << rendererModule
              << " | Map: " << mapName << "\n";
    fs::path gameRootPath = fs::weakly_canonical(rootDir / modName);
    std::string gameRoot = gameRootPath.string() + "/";
    fs::path gameBinDir = gameRootPath / "bin";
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
    ctx->fs->Init(gameRoot.c_str());
    ctx->mapLoader->SetFileSystem(ctx->fs);
    ctx->renderer->SetGameRoot(gameRoot.c_str());
    if (!noSound)
    {
        ctx->audio->Init(gameRoot.c_str());
    }
    ctx->renderer->SetConsole(ctx->console);
    if (devMode)
    {
        ctx->console->Print("[Launcher] Developer mode enabled (-dev)");
    }
    if (openConsole && !ctx->console->IsVisible())
    {
        ctx->console->ToggleVisible();
    }
#ifdef STEAM_BUILD
    SteamBridge_Init();
#endif
    if (!ctx->platform->Init("Retro Engine", winWidth, winHeight, graphicsAPI, windowMode))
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
    serverGame = createServerGame(ctx);
    clientGame = createClientGame(ctx);
    if (!serverGame || !serverGame->Initialize(ctx) ||
        !clientGame || !clientGame->Initialize(ctx))
    {
        std::cerr << "Failed to initialize server/client game\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }
    for (const auto &cmd : startupCommands)
    {
        ExecuteConsoleCommand(ctx->console, cmd);
    }
    bool isRemoteClient = !connectAddr.empty();
    if (!isRemoteClient && !serverGame->LoadMap(mapName.c_str()))
    {
        std::cerr << "Failed to load map: " << mapName << "\n";
        DestroyAll(ctx, serverGame, clientGame, mods);
        return 1;
    }
    bool running = true;
    PlatformEvent e;
    auto lastTime = std::chrono::high_resolution_clock::now();
    std::vector<EntityStatePOD> entitySnapshot(2048);
    std::vector<DebugLine> debugLines(8192);
    UdpSocket clientSock;
    NetAddress serverNetAddr{};
    auto recvSnapPkt = std::make_unique<NetSnapshotPacket>();
    if (isRemoteClient)
    {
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
            dt = 0.1f;
        while (ctx->platform->PollEvent(&e))
        {
            if (e.type == PlatformEvent::Quit)
            {
                running = false;
            }
            clientGame->OnEvent(e);
            ctx->renderer->ProcessImGuiEvent(ctx->platform->GetNativeEvent());
        }
        PlayerInputCmd cmd{};
        clientGame->SampleInput(dt, &cmd);
        if (isRemoteClient)
        {
            NetCmdPacket pkt{};
            pkt.cmd = cmd;
            clientSock.SendTo(&pkt, sizeof(pkt), serverNetAddr);
            int bytes = 0;
            while ((bytes = clientSock.RecvFrom(recvSnapPkt.get(), sizeof(NetSnapshotPacket))) > 0)
            {
                if (bytes >= static_cast<int>(offsetof(NetSnapshotPacket, entities)) &&
                    recvSnapPkt->magic == kNetMagic &&
                    recvSnapPkt->type == PKT_SERVER_SNAPSHOT)
                {
                    clientGame->OnServerSnapshot(
                        recvSnapPkt->player,
                        recvSnapPkt->entities,
                        recvSnapPkt->entityCount,
                        nullptr, 0);
                }
            }
            clientGame->ClientTick(dt);
        }
        else
        {
            serverGame->ServerTick(dt, cmd);
            PlayerStatePOD playerState{};
            serverGame->GetPlayerState(&playerState);
            uint32_t entCount = serverGame->BuildEntitySnapshot(
                entitySnapshot.data(), static_cast<uint32_t>(entitySnapshot.size()));
            uint32_t lineCount = serverGame->BuildDebugLines(
                debugLines.data(), static_cast<uint32_t>(debugLines.size()));
            DynamicLightPOD dynLights[16]{};
            uint32_t lightCount = serverGame->BuildDynamicLights(dynLights, 16);
            clientGame->OnServerSnapshot(playerState, entitySnapshot.data(), entCount,
                                         debugLines.data(), lineCount,
                                         dynLights, lightCount);
            clientGame->ClientTick(dt);
        }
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
    clientGame->Shutdown();
    serverGame->Shutdown();
    DestroyAll(ctx, serverGame, clientGame, mods);
#ifdef STEAM_BUILD
    SteamBridge_Shutdown();
#endif
    std::cout << "=== Engine Shutdown ===\n";
    return 0;
}

int main(int argc, char *argv[])
{
    LaunchMode mode = LaunchMode::None;
    int modeFlagCount = 0;
    std::vector<char *> forwardedArgs;
    forwardedArgs.reserve(static_cast<size_t>(argc));
    forwardedArgs.push_back(argv[0]);
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0)
        {
            PrintHelp();
            return 0;
        }
        if (std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0)
        {
            PrintVersion();
            return 0;
        }
        if (std::strcmp(argv[i], "-game") == 0)
        {
            mode = LaunchMode::Game;
            ++modeFlagCount;
        }
        else if (std::strcmp(argv[i], "-editor") == 0)
        {
            mode = LaunchMode::Editor;
            ++modeFlagCount;
        }
        else if (std::strcmp(argv[i], "-compiler") == 0)
        {
            mode = LaunchMode::Compiler;
            ++modeFlagCount;
        }
        else if (std::strcmp(argv[i], "-dedicated") == 0)
        {
            mode = LaunchMode::Dedicated;
            ++modeFlagCount;
        }        
        else
        {
            forwardedArgs.push_back(argv[i]);
        }
    }
    // Strict mutual exclusion check before touching any libraries
    if (modeFlagCount > 1)
    {
        std::cerr << "[Launcher] Error: -game, -editor, -compiler, and -dedicated are mutually exclusive.\n"
                  << "Run 'launcher --help' for usage.\n";
        return 1;
    }
    if (mode == LaunchMode::None)
    {
        mode = LaunchMode::Game;
    }
    fs::path rootDir = GetExecutableDir();
    fs::path binDir = rootDir / "bin";
#ifdef _WIN32
    SetDllDirectoryA(binDir.string().c_str());
#endif
    int forwardedArgc = static_cast<int>(forwardedArgs.size());
    char **forwardedArgv = forwardedArgs.data();
    if (mode == LaunchMode::Editor)
    {
        LibHandle editorLib = LoadModuleFromDir(binDir, "editor");
        if (!editorLib)
            return 1;
        auto runEditor = LoadSymbol<RunEditorFn>(editorLib, "RunEditor");
        if (!runEditor)
        {
            UnloadLib(editorLib);
            return 1;
        }
        int ret = runEditor(forwardedArgc, forwardedArgv);
        UnloadLib(editorLib);
        return ret;
    }
    if (mode == LaunchMode::Compiler)
    {
        LibHandle compilerLib = LoadModuleFromDir(binDir, "compiler");
        if (!compilerLib)
            return 1;
        auto runCompiler = LoadSymbol<RunCompilerFn>(compilerLib, "RunCompiler");
        if (!runCompiler)
        {
            UnloadLib(compilerLib);
            return 1;
        }
        int ret = runCompiler(forwardedArgc, forwardedArgv);
        UnloadLib(compilerLib);
        return ret;
    }
    if (mode == LaunchMode::Dedicated)
    {
        LibHandle dedicatedLib = LoadModuleFromDir(binDir, "dedicated");
        if (!dedicatedLib)
            return 1;

        auto runDedicated = LoadSymbol<RunDedicatedServerFn>(dedicatedLib, "RunDedicatedServer");
        if (!runDedicated)
        {
            UnloadLib(dedicatedLib);
            return 1;
        }

        int ret = runDedicated(forwardedArgc, forwardedArgv);
        UnloadLib(dedicatedLib);
        return ret;
    }    
    return RunGameMode(forwardedArgc, forwardedArgv, rootDir, binDir);
}