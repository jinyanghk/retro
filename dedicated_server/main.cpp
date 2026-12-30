#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>
#include <csignal>
#include <cstring>
#include <filesystem>

#include "EngineContext.h"
#include "IServerGame.h"
#include "IPhysics.h"
#include "IFileSystem.h"
#include "IConsole.h"
#include "IMapLoader.h"
#include "NetSocket.h"
#include "RetroAPI.h"

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
    using LibHandle = HMODULE;
    static LibHandle LoadLib(const char* p) { return LoadLibraryA(p); }
    static void* GetSym(LibHandle h, const char* n) { return reinterpret_cast<void*>(GetProcAddress(h, n)); }
    static void UnloadLib(LibHandle h) { if (h) FreeLibrary(h); }
    static constexpr const char* kLibExt = ".dll";
#else
    #include <dlfcn.h>
    #include <unistd.h>
    #ifdef __APPLE__
        #include <mach-o/dyld.h>
        static constexpr const char* kLibExt = ".dylib";
    #else
        static constexpr const char* kLibExt = ".so";
    #endif
    using LibHandle = void*;
    static LibHandle LoadLib(const char* p) { return dlopen(p, RTLD_NOW | RTLD_LOCAL); }
    static void* GetSym(LibHandle h, const char* n) { return dlsym(h, n); }
    static void UnloadLib(LibHandle h) { if (h) dlclose(h); }
#endif

namespace fs = std::filesystem;
static std::atomic<bool> g_running{true};

static void OnSignal(int) { g_running = false; }

static fs::path GetExeDir() {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) return fs::path(buf).parent_path();
#elif defined(__APPLE__)
    char buf[4096]; uint32_t sz = sizeof(buf);
    if (_NSGetExecutablePath(buf, &sz) == 0) return fs::weakly_canonical(fs::path(buf)).parent_path();
#else
    char buf[4096];
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) { buf[len] = '\0'; return fs::path(buf).parent_path(); }
#endif
    return fs::current_path();
}

RETRO_EXTERN_C int RunDedicatedServer(int argc, char* argv[]) {
    std::signal(SIGINT, OnSignal);
    std::signal(SIGTERM, OnSignal);

    std::string gameName = "hl2";
    std::string mapName = "d1_town_01";
    int tickRate = 66;
    uint16_t port = 27015;
    for (int i = 1; i < argc; ++i) {
        if ((std::strcmp(argv[i], "-mod") == 0 || std::strcmp(argv[i], "-game") == 0) && i + 1 < argc) gameName = argv[++i];
        else if (std::strcmp(argv[i], "+map") == 0 && i + 1 < argc) mapName = argv[++i];
        else if (std::strcmp(argv[i], "-tickrate") == 0 && i + 1 < argc) tickRate = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "-port") == 0 && i + 1 < argc) port = static_cast<uint16_t>(std::atoi(argv[++i]));
    }

    fs::path rootDir = GetExeDir();
    fs::path binDir = rootDir / "bin";
    fs::path gameRootPath = fs::weakly_canonical(rootDir / gameName);
    std::string gameRoot = gameRootPath.string() + "/";
    fs::path gameBinDir = gameRootPath / "bin";

#ifdef _WIN32
    SetDllDirectoryA(binDir.string().c_str());
#endif

    LibHandle physLib   = LoadLib((binDir / (std::string("libphysics") + kLibExt)).string().c_str());
    LibHandle engLib    = LoadLib((binDir / (std::string("libengine") + kLibExt)).string().c_str());
    LibHandle serverLib = LoadLib((gameBinDir / (std::string("libserver") + kLibExt)).string().c_str());
    if (!physLib || !engLib || !serverLib) {
        std::cerr << "[DedicatedServer] Failed to load core server libraries.\n";
        return 1;
    }

    auto createPhysics    = (IPhysics* (*)())GetSym(physLib, "CreatePhysics");
    auto destroyPhysics   = (void (*)(IPhysics*))GetSym(physLib, "DestroyPhysics");
    auto createFS         = (IFileSystem* (*)())GetSym(engLib, "CreateFileSystem");
    auto destroyFS        = (void (*)(IFileSystem*))GetSym(engLib, "DestroyFileSystem");
    auto createConsole    = (IConsole* (*)())GetSym(engLib, "CreateConsole");
    auto destroyConsole   = (void (*)(IConsole*))GetSym(engLib, "DestroyConsole");
    auto createMapLoader  = (IMapLoader* (*)())GetSym(engLib, "CreateMapLoader");
    auto destroyMapLoader = (void (*)(IMapLoader*))GetSym(engLib, "DestroyMapLoader");
    auto createServer     = (IServerGame* (*)(EngineContext*))GetSym(serverLib, "CreateServerGame");
    auto destroyServer    = (void (*)(IServerGame*))GetSym(serverLib, "DestroyServerGame");

    EngineContext ctx{};
    ctx.abiVersion = RETRO_ENGINE_ABI_VERSION;
    ctx.gameRoot   = gameRoot.c_str();
    ctx.physics    = createPhysics();
    ctx.fs         = createFS();
    ctx.console    = createConsole();
    ctx.mapLoader  = createMapLoader();

    ctx.fs->Init(gameRoot.c_str());
    ctx.mapLoader->SetFileSystem(ctx.fs);
    if (!ctx.physics->Init()) {
        std::cerr << "[DedicatedServer] Physics init failed.\n";
        return 1;
    }

    IServerGame* server = createServer(&ctx);
    if (!server || !server->Initialize(&ctx)) {
        std::cerr << "[DedicatedServer] ServerGame init failed.\n";
        return 1;
    }
    if (!server->LoadMap(mapName.c_str())) {
        std::cerr << "[DedicatedServer] Failed to load map: " << mapName << "\n";
        return 1;
    }

    std::cout << "[DedicatedServer] Running at " << tickRate << " tick/s. Press Ctrl+C to stop.\n";

    // Optional background thread for interactive console commands (e.g., "pos", "quit")
    std::thread inputThread([&]() {
        std::string line;
        while (g_running && std::getline(std::cin, line)) {
            if (line == "quit" || line == "exit") { g_running = false; break; }
            for (char c : line) ctx.console->AddInputChar(c);
            ctx.console->SubmitInput();
        }
    });
    inputThread.detach();

    UdpSocket::InitSubsystem();
    UdpSocket netSock;
    if (!netSock.Open(port)) {
        std::cerr << "[DedicatedServer] Failed to bind UDP port " << port << "\n";
        return 1;
    }
    std::cout << "[DedicatedServer] Listening on UDP 0.0.0.0:" << port
              << " at " << tickRate << " tick/s.\n";

    NetAddress activeClient{};
    PlayerInputCmd latestCmd{};
    auto snapPkt = std::make_unique<NetSnapshotPacket>();

    const float fixedDt = 1.0f / static_cast<float>(tickRate);
    const auto tickDuration = std::chrono::duration<double>(fixedDt);
    uint32_t tickCount = 0;

    while (g_running) {
        auto frameStart = std::chrono::steady_clock::now();

        // 1. Drain incoming client input packets (keep most recent command)
        NetCmdPacket cmdPkt{};
        NetAddress sender{};
        while (netSock.RecvFrom(&cmdPkt, sizeof(cmdPkt), &sender) == sizeof(cmdPkt)) {
            if (cmdPkt.magic == kNetMagic && cmdPkt.type == PKT_CLIENT_CMD) {
                if (!activeClient.valid) {
                    char ipStr[INET_ADDRSTRLEN]{};
                    inet_ntop(AF_INET, &sender.addr.sin_addr, ipStr, sizeof(ipStr));
                    std::cout << "[DedicatedServer] Client connected from "
                              << ipStr << ":" << ntohs(sender.addr.sin_port) << "\n";
                }
                activeClient = sender;
                latestCmd = cmdPkt.cmd;
            }
        }

        // 2. Step authoritative server simulation
        server->ServerTick(fixedDt, latestCmd);
        tickCount++;

        // 3. Send snapshot back to connected client
        if (activeClient.valid) {
            snapPkt->magic = kNetMagic;
            snapPkt->type = PKT_SERVER_SNAPSHOT;
            snapPkt->serverTick = tickCount;
            server->GetPlayerState(&snapPkt->player);
            snapPkt->entityCount = server->BuildEntitySnapshot(snapPkt->entities, kMaxNetEntities);

            size_t headerBytes = offsetof(NetSnapshotPacket, entities);
            size_t payloadBytes = headerBytes + snapPkt->entityCount * sizeof(EntityStatePOD);
            netSock.SendTo(snapPkt.get(), payloadBytes, activeClient);
        }

        auto elapsed = std::chrono::steady_clock::now() - frameStart;
        if (elapsed < tickDuration) {
            std::this_thread::sleep_for(tickDuration - elapsed);
        }
    }

    netSock.Close();
    UdpSocket::ShutdownSubsystem();

    server->Shutdown();
    destroyServer(server);
    destroyMapLoader(ctx.mapLoader);
    destroyConsole(ctx.console);
    ctx.fs->Shutdown(); destroyFS(ctx.fs);
    ctx.physics->Shutdown(); destroyPhysics(ctx.physics);

    UnloadLib(serverLib);
    UnloadLib(engLib);
    UnloadLib(physLib);
    std::cout << "[DedicatedServer] Clean shutdown.\n";
    return 0;
}
