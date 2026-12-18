// steam_bridge.cpp
#include "steam_bridge.h"
#include <filesystem>
#include <string>

#ifdef _WIN32
    #include <windows.h>
    using LibHandle = HMODULE;
    #define LOAD_LIB(name) LoadLibraryA(name)
    #define GET_SYM(lib, fn) GetProcAddress(lib, fn)
    #define CLOSE_LIB(lib) FreeLibrary(lib)
    #ifdef _WIN64
        static const char* STEAM_LIB_NAME = "steam_api64.dll";
    #else
        static const char* STEAM_LIB_NAME = "steam_api.dll";
    #endif
#elif defined(__APPLE__)
    #include <dlfcn.h>
    #include <mach-o/dyld.h>
    using LibHandle = void*;
    #define LOAD_LIB(name) dlopen(name, RTLD_LAZY)
    #define GET_SYM(lib, fn) dlsym(lib, fn)
    #define CLOSE_LIB(lib) dlclose(lib)
    static const char* STEAM_LIB_NAME = "libsteam_api.dylib";
#else
    #include <dlfcn.h>
    #include <unistd.h>
    using LibHandle = void*;
    #define LOAD_LIB(name) dlopen(name, RTLD_LAZY)
    #define GET_SYM(lib, fn) dlsym(lib, fn)
    #define CLOSE_LIB(lib) dlclose(lib)
    static const char* STEAM_LIB_NAME = "libsteam_api.so";
#endif

namespace fs = std::filesystem;

static fs::path GetSteamBridgeExeDir() {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return fs::path(buf).parent_path();
    }
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) {
        return fs::weakly_canonical(fs::path(buf)).parent_path();
    }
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

// Flat C API function signatures from steam_api_flat.h
using FnInitFlat         = int (*)(char* pszOutErrMsg); // 0 = k_ESteamAPIInitResult_OK
using FnShutdown         = void (*)();
using FnRunCallbacks     = void (*)();
using FnSteamUserStats   = void* (*)();
using FnSetAchievement   = bool (*)(void* self, const char* pchName);
using FnStoreStats       = bool (*)(void* self);

static LibHandle        s_lib = nullptr;
static bool             s_initialized = false;
static FnShutdown       pShutdown = nullptr;
static FnRunCallbacks   pRunCallbacks = nullptr;
static FnSteamUserStats pSteamUserStats = nullptr;
static FnSetAchievement pSetAchievement = nullptr;
static FnStoreStats     pStoreStats = nullptr;

bool SteamBridge_Init() {
    fs::path exeDir = GetSteamBridgeExeDir();
    fs::path binLibPath = exeDir / "bin" / STEAM_LIB_NAME;

    // 1. Try <root>/bin/<steam_api> first
    s_lib = LOAD_LIB(binLibPath.string().c_str());

    // 2. Fallback to executable directory or default loader path
    if (!s_lib) {
        s_lib = LOAD_LIB((exeDir / STEAM_LIB_NAME).string().c_str());
    }
    if (!s_lib) {
        s_lib = LOAD_LIB(STEAM_LIB_NAME);
    }
    if (!s_lib) return false; // Standalone build without Steam DLL

    auto pInitFlat  = (FnInitFlat)GET_SYM(s_lib, "SteamAPI_InitFlat");
    pShutdown       = (FnShutdown)GET_SYM(s_lib, "SteamAPI_Shutdown");
    pRunCallbacks   = (FnRunCallbacks)GET_SYM(s_lib, "SteamAPI_RunCallbacks");
    pSteamUserStats = (FnSteamUserStats)GET_SYM(s_lib, "SteamAPI_SteamUserStats_v013"); // Check your SDK version
    pSetAchievement = (FnSetAchievement)GET_SYM(s_lib, "SteamAPI_ISteamUserStats_SetAchievement");
    pStoreStats     = (FnStoreStats)GET_SYM(s_lib, "SteamAPI_ISteamUserStats_StoreStats");

    if (!pInitFlat || !pShutdown || !pRunCallbacks || !pSteamUserStats || !pSetAchievement || !pStoreStats) {
        CLOSE_LIB(s_lib);
        s_lib = nullptr;
        return false;
    }

    char errMsg[1024] = {0};
    if (pInitFlat(errMsg) != 0) {
        // Steam client isn't running or user doesn't own the app
        CLOSE_LIB(s_lib);
        s_lib = nullptr;
        return false;
    }

    s_initialized = true;
    return true;
}

void SteamBridge_Update() {
    if (s_initialized) {
        pRunCallbacks();
    }
}

void SteamBridge_UnlockAchievement(const char* achievementId) {
    if (!s_initialized) return;

    void* userStats = pSteamUserStats();
    if (userStats) {
        pSetAchievement(userStats, achievementId);
        pStoreStats(userStats); // Triggers the Steam overlay popup immediately
    }
}

void SteamBridge_Shutdown() {
    if (s_initialized) {
        pShutdown();
        s_initialized = false;
    }
    if (s_lib) {
        CLOSE_LIB(s_lib);
        s_lib = nullptr;
    }
}
