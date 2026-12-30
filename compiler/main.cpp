#include "MapCompiler.h"
#include "RetroAPI.h"
#include <iostream>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#elif defined(__APPLE__)
    #include <mach-o/dyld.h>
#else
    #include <unistd.h>
#endif

namespace fs = std::filesystem;

static fs::path GetRootDir() {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        fs::path dir = fs::path(buf).parent_path();
        return (dir.filename() == "bin") ? dir.parent_path() : dir;
    }
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) {
        fs::path dir = fs::weakly_canonical(fs::path(buf)).parent_path();
        return (dir.filename() == "bin") ? dir.parent_path() : dir;
    }
#else
    char buf[4096];
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) {
        buf[len] = '\0';
        fs::path dir = fs::path(buf).parent_path();
        return (dir.filename() == "bin") ? dir.parent_path() : dir;
    }
#endif
    return fs::current_path();
}

RETRO_EXTERN_C int RunCompiler(int argc, char** argv) {
    bool genNavGrid = false;
    bool doLightBake = false;
    std::string modName = "hl2";
    std::string mapName = "";
    std::string inPath = "";
    std::string outPath = "";

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--nav") == 0 || std::strcmp(argv[i], "-n") == 0) {
            genNavGrid = true;
        } else if (std::strcmp(argv[i], "--bake") == 0 || std::strcmp(argv[i], "-b") == 0) {
            doLightBake = true;
        } else if ((std::strcmp(argv[i], "-mod") == 0 || std::strcmp(argv[i], "-game") == 0) && i + 1 < argc) {
            modName = argv[++i];
        } else if ((std::strcmp(argv[i], "-m") == 0 || std::strcmp(argv[i], "--map") == 0) && i + 1 < argc) {
            mapName = argv[++i];
        } else if (std::strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            inPath = argv[++i];
        } else if (std::strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            outPath = argv[++i];
        }
    }

    if (!mapName.empty()) {
        fs::path mapBase = GetRootDir() / modName / "maps" / mapName;
        if (inPath.empty())  inPath  = mapBase.string() + ".json";
        if (outPath.empty()) outPath = mapBase.string() + ".bvh";
    }

    if (inPath.empty() || outPath.empty()) {
        std::cerr << "[Compiler] Error: Specify -m <mapname> (with optional -mod <dir>) or -i <input.json> -o <output.bvh>.\n"
                  << "Usage: launcher -compiler [-n|--nav] [-b|--bake] -mod <dir> -m <mapname>\n";
        return 1;
    }

    std::cout << "[Compiler] Input: " << inPath << " -> Output: " << outPath << "\n";

    MapData map;
    if (!ParseJson(inPath.c_str(), map)) return 1;

    MeshBuffers renderMesh, collisionMesh;
    BuildBrushMeshes(map.brushes, renderMesh, collisionMesh);

    if (doLightBake) {
        LightBakeOptions bakeOpts;
        bakeOpts.enabled = true;      
        BakeVertexLighting(map, renderMesh, collisionMesh, bakeOpts);
    } else {
        std::cout << "[LightBaker] Skipped (use --bake to enable)\n";
    }

    std::vector<NodeRecord> nodeRecs;
    std::vector<uint32_t> nodeLinks;

    NavGrid navGrid;
    if (genNavGrid) {
        BuildNodeGraph(map, collisionMesh, nodeRecs, nodeLinks);     
        printf("[Main] NodeRecs size before PackLumps: %zu, Links: %zu\n", nodeRecs.size(), nodeLinks.size());
    } else {
        std::cout << "[NodeGraph] Skipped (use --nav to enable)\n";
    }

    if (!PackLumps(map, renderMesh, collisionMesh,
                   navGrid, 
                   nodeRecs, nodeLinks,
                   outPath.c_str()))
        return 1;
    return 0;
}