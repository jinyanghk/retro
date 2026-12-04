#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    // Default to models/alyx.gltf if no command-line argument is provided
    fs::path gltfPath = (argc > 1) ? fs::path(argv[1]) : fs::path("models/alyx.gltf");

    if (!fs::exists(gltfPath)) {
        std::cerr << "[Error] glTF file not found: " << fs::absolute(gltfPath) << "\n";
        return 1;
    }

    // Assimp resolves all relative URIs (.bin and textures) against this folder
    fs::path gltfDir = fs::canonical(gltfPath).parent_path();

    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(
        gltfPath.string(),
        aiProcess_Triangulate | aiProcess_FlipUVs
    );

    if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode) {
        std::cerr << "[Assimp Error] " << importer.GetErrorString() << "\n";
        return 1;
    }

    std::cout << "Loaded:    " << gltfPath.string() << "\n";
    std::cout << "Base Dir:  " << gltfDir.string() << "\n";
    std::cout << "Meshes:    " << scene->mNumMeshes << "\n";
    std::cout << "Materials: " << scene->mNumMaterials << "\n\n";

    // Texture types commonly populated by Assimp's glTF2 importer
    const std::vector<std::pair<aiTextureType, std::string>> texTypes = {
        {aiTextureType_BASE_COLOR, "BASE_COLOR"},
        {aiTextureType_DIFFUSE,    "DIFFUSE"},
        {aiTextureType_NORMALS,    "NORMALS"},
        {aiTextureType_UNKNOWN,    "METALLIC_ROUGHNESS / OTHER"},
        {aiTextureType_EMISSIVE,   "EMISSIVE"},
        {aiTextureType_LIGHTMAP,   "OCCLUSION"}
    };

    int totalTextures = 0;
    int missingTextures = 0;

    for (unsigned int i = 0; i < scene->mNumMaterials; ++i) {
        aiMaterial* mat = scene->mMaterials[i];
        aiString matName;
        mat->Get(AI_MATKEY_NAME, matName);
        std::cout << "Material [" << i << "]: " << matName.C_Str() << "\n";

        for (const auto& [type, label] : texTypes) {
            unsigned int count = mat->GetTextureCount(type);
            for (unsigned int t = 0; t < count; ++t) {
                aiString texUri;
                if (mat->GetTexture(type, t, &texUri) == AI_SUCCESS) {
                    totalTextures++;
                    std::string uriStr = texUri.C_Str();

                    // Check if Assimp embedded the texture (starts with '*')
                    if (!uriStr.empty() && uriStr[0] == '*') {
                        std::cout << "  [" << label << "] Embedded texture: " << uriStr << "\n";
                        continue;
                    }

                    // Resolve relative URI against the .gltf file's directory
                    fs::path resolvedPath = fs::weakly_canonical(gltfDir / uriStr);
                    bool exists = fs::exists(resolvedPath);

                    if (exists) {
                        std::cout << "  [OK]      [" << label << "] " << uriStr
                                  << "\n            -> " << resolvedPath.string() << "\n";
                    } else {
                        missingTextures++;
                        std::cout << "  [MISSING] [" << label << "] " << uriStr
                                  << "\n            -> Expected at: " << resolvedPath.string() << "\n";
                    }
                }
            }
        }
    }

    std::cout << "\nSummary: " << (totalTextures - missingTextures) << "/" << totalTextures
              << " external textures resolved successfully.\n";

    return (missingTextures == 0) ? 0 : 1;
}
