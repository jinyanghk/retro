// steam_bridge.cpp
#include "steam_bridge.h"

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
#else
    #include <dlfcn.h>
    using LibHandle = void*;
    #define LOAD_LIB(name) dlopen(name, RTLD_LAZY)
    #define GET_SYM(lib, fn) dlsym(lib, fn)
    #define CLOSE_LIB(lib) dlclose(lib)
    #ifdef __APPLE__
        static const char* STEAM_LIB_NAME = "libsteam_api.dylib";
    #else
        static const char* STEAM_LIB_NAME = "libsteam_api.so";
    #endif
#endif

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
    s_lib = LOAD_LIB(STEAM_LIB_NAME);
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
