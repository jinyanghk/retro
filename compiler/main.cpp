#include "MapCompiler.h"
#include "RetroAPI.h"
#include <iostream>
#include <cstring>
#include "version.h"

RETRO_EXTERN_C int RunCompiler(int argc, char** argv) {
    std::cout << "branch: " << Version::GIT_BRANCH 
              << ", commit: " << Version::GIT_HASH << ", " 
              << Version::CMAKE_BUILD_TYPE << std::endl;

    bool genNavGrid = false;
    bool doLightBake = false;
    std::string inPath = "";
    std::string outPath = "";

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--nav") == 0 || std::strcmp(argv[i], "-n") == 0) {
            genNavGrid = true;
        } else if (std::strcmp(argv[i], "--bake") == 0 || std::strcmp(argv[i], "-b") == 0) {
            doLightBake = true;
        } else if (std::strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            inPath = argv[++i];
        } else if (std::strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            outPath = argv[++i];
        }
    }

    if (inPath.empty() || outPath.empty()) {
        std::cerr << "[Compiler] Error: Both -i <input.json> and -o <output.bvh> are required.\n"
                  << "Usage: launcher -compiler [-n|--nav] [-b|--bake] -i <input.json> -o <output.bvh>\n";
        return 1;
    }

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