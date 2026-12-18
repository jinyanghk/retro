// renderer_vk/VkModelCache.cpp
#include "VkModelCache.h"
#include "VkTextureCache.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

struct VkModelVertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::ivec4 boneIds{0};
    glm::vec4  boneWeights{0.0f};
};

void VkModelCache::Init(VkPhysicalDevice physDev, VkDevice device, VkTextureCache* texCache) {
    m_physDev  = physDev;
    m_device   = device;
    m_texCache = texCache;
}

void VkModelCache::Shutdown() {
    if (m_device == VK_NULL_HANDLE) return;
    for (auto& kv : m_models) {
        for (auto& sm : kv.second.meshes) {
            if (sm.vb)    vkDestroyBuffer(m_device, sm.vb, nullptr);
            if (sm.vbMem) vkFreeMemory(m_device, sm.vbMem, nullptr);
            if (sm.ib)    vkDestroyBuffer(m_device, sm.ib, nullptr);
            if (sm.ibMem) vkFreeMemory(m_device, sm.ibMem, nullptr);
        }
    }
    m_models.clear();
}

uint32_t VkModelCache::FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(m_physDev, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) &&
            (memProps.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}

bool VkModelCache::CreateHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                    const void* srcData, VkBuffer& buf, VkDeviceMemory& mem) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size        = size;
    bi.usage       = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(m_device, &bi, nullptr, &buf) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(m_device, buf, &req);

    uint32_t memType = FindMemoryType(req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (memType == UINT32_MAX) return false;

    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize  = req.size;
    ai.memoryTypeIndex = memType;
    if (vkAllocateMemory(m_device, &ai, nullptr, &mem) != VK_SUCCESS) return false;

    vkBindBufferMemory(m_device, buf, mem, 0);
    if (srcData) {
        void* mapped = nullptr;
        vkMapMemory(m_device, mem, 0, size, 0, &mapped);
        std::memcpy(mapped, srcData, size);
        vkUnmapMemory(m_device, mem);
    }
    return true;
}

const VkLoadedModel* VkModelCache::GetModel(const std::string& relOrFullPath) {
    if (relOrFullPath.empty()) return nullptr;
    auto it = m_models.find(relOrFullPath);
    if (it != m_models.end()) {
        return it->second.meshes.empty() ? nullptr : &it->second;
    }

    // 1. Normalize slashes and lowercase relative path (for case-sensitive filesystems)
    std::string resolvedRel = relOrFullPath;
    std::replace(resolvedRel.begin(), resolvedRel.end(), '\\', '/');
    if (m_gameRoot.empty() || resolvedRel.find(m_gameRoot) != 0) {
        std::transform(resolvedRel.begin(), resolvedRel.end(), resolvedRel.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    } else {
        std::string tail = resolvedRel.substr(m_gameRoot.size());
        std::transform(tail.begin(), tail.end(), tail.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        resolvedRel = m_gameRoot + tail;
    }

    // Remap .mdl -> .gltf if needed
    if (resolvedRel.size() > 4 &&
        resolvedRel.substr(resolvedRel.size() - 4) == ".mdl") {
        resolvedRel = resolvedRel.substr(0, resolvedRel.size() - 4) + ".gltf";
    }

    std::string fullPath = resolvedRel;
    if (!m_gameRoot.empty() && fullPath.find(m_gameRoot) != 0 && !fs::exists(fullPath)) {
        fullPath = m_gameRoot + resolvedRel;
    }

    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(fullPath, 
        aiProcess_Triangulate 
        | aiProcess_GenSmoothNormals
        | aiProcess_CalcTangentSpace
        | aiProcess_FlipUVs); 

    VkLoadedModel model{};
    if (!scene || !scene->mRootNode || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE)) {
        std::cerr << "[VkModelCache] Failed to load model: " << fullPath << "\n";
        m_models[relOrFullPath] = std::move(model);
        return nullptr;
    }

    fs::path modelDir = fs::path(fullPath).parent_path();
    model.bboxMin = glm::vec3(1e9f);
    model.bboxMax = glm::vec3(-1e9f);

    for (unsigned int m = 0; m < scene->mNumMeshes; ++m) {
        aiMesh* mesh = scene->mMeshes[m];
        std::vector<VkModelVertex> verts(mesh->mNumVertices);

        for (unsigned int i = 0; i < mesh->mNumVertices; ++i) {
            verts[i].pos = glm::vec3(mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z);
            model.bboxMin = glm::min(model.bboxMin, verts[i].pos);
            model.bboxMax = glm::max(model.bboxMax, verts[i].pos);

            if (mesh->HasNormals()) {
                verts[i].normal = glm::vec3(mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z);
            } else {
                verts[i].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            }

            if (mesh->mTextureCoords[0]) {
                // Match renderer_gl/ModelLoader.cpp (1.0f - y because VkTextureCache uses flip=false)
                verts[i].uv = glm::vec2(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y);
            } else {
                verts[i].uv = glm::vec2(0.0f);
            }
        }

        std::vector<uint32_t> indices;
        indices.reserve(mesh->mNumFaces * 3);
        for (unsigned int f = 0; f < mesh->mNumFaces; ++f) {
            const aiFace& face = mesh->mFaces[f];
            for (unsigned int j = 0; j < face.mNumIndices; ++j) {
                indices.push_back(face.mIndices[j]);
            }
        }

        if (verts.empty() || indices.empty()) continue;

        VkSubMesh sm{};
        sm.indexCount = static_cast<uint32_t>(indices.size());

        if (!CreateHostBuffer(verts.size() * sizeof(VkModelVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              verts.data(), sm.vb, sm.vbMem) ||
            !CreateHostBuffer(indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                              indices.data(), sm.ib, sm.ibMem)) {
            continue;
        }

        // 2. Match renderer_gl/ModelLoader.cpp texture URI resolution first (aiTextureType_BASE_COLOR / DIFFUSE)
        if (m_texCache && mesh->mMaterialIndex < scene->mNumMaterials) {
            aiMaterial* mat = scene->mMaterials[mesh->mMaterialIndex];
            fs::path foundPath;

            aiString texPath;
            if (mat->GetTexture(aiTextureType_BASE_COLOR, 0, &texPath) == AI_SUCCESS ||
                mat->GetTexture(aiTextureType_DIFFUSE, 0, &texPath) == AI_SUCCESS) {
                std::string uri = texPath.C_Str();
                std::replace(uri.begin(), uri.end(), '\\', '/');
                std::transform(uri.begin(), uri.end(), uri.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                if (!uri.empty() && uri[0] != '*') {
                    std::string cleanUri = uri;
                    size_t pos = 0;
                    while ((pos = cleanUri.find("../")) != std::string::npos) {
                        cleanUri.erase(pos, 3);
                    }

                    fs::path cand1 = fs::path(m_gameRoot) / cleanUri;
                    fs::path cand2 = modelDir / uri;
                    if (fs::exists(cand1) && fs::is_regular_file(cand1)) {
                        foundPath = cand1;
                    } else if (fs::exists(cand2) && fs::is_regular_file(cand2)) {
                        foundPath = cand2;
                    }
                }
            }

            // Fallback: resolve via material name if texture URI didn't match
            if (foundPath.empty()) {
                std::string matName = mat->GetName().C_Str();
                std::replace(matName.begin(), matName.end(), '\\', '/');
                std::string lowerName = matName;
                std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), ::tolower);

                fs::path rawP(lowerName);
                std::string pngName = rawP.stem().string() + ".png";

                fs::path direct1 = fs::path(m_gameRoot) / "materials" / (lowerName + ".png");
                fs::path direct2 = fs::path(m_gameRoot) / "materials" / lowerName;
                fs::path direct3 = modelDir / pngName;

                if (fs::exists(direct1)) {
                    foundPath = direct1;
                } else if (fs::exists(direct2) && fs::is_regular_file(direct2)) {
                    foundPath = direct2;
                } else if (fs::exists(direct3)) {
                    foundPath = direct3;
                } else if (!m_gameRoot.empty() && !pngName.empty() && pngName != ".png") {
                    fs::path matRoot = fs::path(m_gameRoot) / "materials";
                    if (fs::exists(matRoot)) {
                        for (auto& entry : fs::recursive_directory_iterator(matRoot)) {
                            if (entry.is_regular_file()) {
                                std::string fn = entry.path().filename().string();
                                std::transform(fn.begin(), fn.end(), fn.begin(), ::tolower);
                                if (fn == pngName) {
                                    foundPath = entry.path();
                                    break;
                                }
                            }
                        }
                    }
                }
            }

            if (!foundPath.empty()) {
                sm.texDescSet = m_texCache->GetTextureByPathDescriptor(foundPath.string());
                sm.hasTexture = (sm.texDescSet != VK_NULL_HANDLE);
            } else {
                std::cerr << "[VkModelCache] Missing texture for mesh in " << relOrFullPath
                          << " (mat: " << mat->GetName().C_Str() << ")\n";
            }
        }

        if (!sm.hasTexture && m_texCache) {
            sm.texDescSet = m_texCache->GetMaterialDescriptor("default");
        }

        model.meshes.push_back(sm);
    }

    auto [inserted, _] = m_models.emplace(relOrFullPath, std::move(model));
    return inserted->second.meshes.empty() ? nullptr : &inserted->second;
}
