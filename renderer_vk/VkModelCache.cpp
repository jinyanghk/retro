// renderer_vk/VkModelCache.cpp
#include "VkModelCache.h"
#include "VkTextureCache.h"
#include "AnimationHelper.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;
// 保 aiScene 生命周期（和 GL 版 g_importers 一样）
static std::vector<std::unique_ptr<Assimp::Importer>> g_vkImporters;

struct VkModelVertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::ivec4 boneIds{0};
    glm::vec4  boneWeights{0.0f};
};

void VkModelCache::Init(VkPhysicalDevice physDev, VkDevice device, VkTextureCache* texCache,
                        VkDescriptorSetLayout bonesSetLayout) {
    m_physDev  = physDev;
    m_device   = device;
    m_texCache = texCache;
    m_bonesSetLayout = bonesSetLayout;

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 256;

    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes    = &poolSize;
    poolInfo.maxSets       = 256;
    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_bonesDescPool) != VK_SUCCESS) {
        m_bonesDescPool = VK_NULL_HANDLE;
    }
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
        if (kv.second.boneBuf)
            vkDestroyBuffer(m_device, kv.second.boneBuf, nullptr);
        if (kv.second.boneBufMem)
            vkFreeMemory(m_device, kv.second.boneBufMem, nullptr);
    }
    m_models.clear();
    g_vkImporters.clear();
    if (m_bonesDescPool) {
        vkDestroyDescriptorPool(m_device, m_bonesDescPool, nullptr);
        m_bonesDescPool = VK_NULL_HANDLE;
    }
}

static void ExtractBoneWeightForVertices(std::vector<VkModelVertex>& vertices,
                                         aiMesh* mesh,
                                         const aiScene* scene,
                                         std::unordered_map<std::string, BoneInfo>& boneMap,
                                         int& boneCounter) {
    for (unsigned int boneIndex = 0; boneIndex < mesh->mNumBones; ++boneIndex) {
        int boneID = -1;
        std::string boneName = mesh->mBones[boneIndex]->mName.C_Str();
        if (boneMap.find(boneName) == boneMap.end()) {
            BoneInfo newBoneInfo;
            newBoneInfo.id = boneCounter;
            aiMatrix4x4 m = mesh->mBones[boneIndex]->mOffsetMatrix;
            newBoneInfo.offset = glm::mat4(
                m.a1, m.b1, m.c1, m.d1,
                m.a2, m.b2, m.c2, m.d2,
                m.a3, m.b3, m.c3, m.d3,
                m.a4, m.b4, m.c4, m.d4);
            boneMap[boneName] = newBoneInfo;
            boneID = boneCounter++;
        } else {
            boneID = boneMap[boneName].id;
        }
        auto weights = mesh->mBones[boneIndex]->mWeights;
        for (unsigned int w = 0; w < mesh->mBones[boneIndex]->mNumWeights; ++w) {
            int vertexId = weights[w].mVertexId;
            float weight = weights[w].mWeight;
            for (int i = 0; i < 4; ++i) {
                if (vertices[vertexId].boneWeights[i] == 0.0f) {
                    vertices[vertexId].boneIds[i] = boneID;
                    vertices[vertexId].boneWeights[i] = weight;
                    break;
                }
            }
        }
    }
}

void VkModelCache::SetGameRoot(const std::string& root) {
    m_gameRoot = root;
    std::replace(m_gameRoot.begin(), m_gameRoot.end(), '\\', '/');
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

// importer 存全局（保 scene 生命周期）
    auto importer = std::make_unique<Assimp::Importer>();
    const aiScene* scene = importer->ReadFile(fullPath,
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
    g_vkImporters.push_back(std::move(importer));
    model.scene = scene;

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
            if (mesh->HasNormals())
                verts[i].normal = glm::vec3(mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z);
            else
                verts[i].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            if (mesh->mTextureCoords[0])
                verts[i].uv = glm::vec2(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y);
            else
                verts[i].uv = glm::vec2(0.0f);
            verts[i].boneIds = glm::ivec4(-1);
            verts[i].boneWeights = glm::vec4(0.0f);
        }

        // 骨骼权重
        ExtractBoneWeightForVertices(verts, mesh, scene, model.boneMap, model.boneCounter);

        std::vector<uint32_t> indices;
        indices.reserve(mesh->mNumFaces * 3);
        for (unsigned int f = 0; f < mesh->mNumFaces; ++f) {
            const aiFace& face = mesh->mFaces[f];
            for (unsigned int j = 0; j < face.mNumIndices; ++j)
                indices.push_back(face.mIndices[j]);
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

    // 动画
    for (unsigned int i = 0; i < scene->mNumAnimations; ++i) {
        aiAnimation* aiAnim = scene->mAnimations[i];
        Animation anim;
        anim.name = aiAnim->mName.C_Str();
        double ticksPerSecond = aiAnim->mTicksPerSecond != 0.0 ? aiAnim->mTicksPerSecond : 25.0;
        anim.duration = (float)(aiAnim->mDuration / ticksPerSecond);
        for (unsigned int j = 0; j < aiAnim->mNumChannels; ++j) {
            aiNodeAnim* channel = aiAnim->mChannels[j];
            BoneAnimation boneAnim;
            boneAnim.name = channel->mNodeName.C_Str();
            for (unsigned int k = 0; k < channel->mNumPositionKeys; ++k) {
                auto& key = channel->mPositionKeys[k];
                boneAnim.positions.push_back({ (float)(key.mTime / ticksPerSecond),
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            for (unsigned int k = 0; k < channel->mNumRotationKeys; ++k) {
                auto& key = channel->mRotationKeys[k];
                boneAnim.rotations.push_back({ (float)(key.mTime / ticksPerSecond),
                    glm::quat(key.mValue.w, key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            for (unsigned int k = 0; k < channel->mNumScalingKeys; ++k) {
                auto& key = channel->mScalingKeys[k];
                boneAnim.scales.push_back({ (float)(key.mTime / ticksPerSecond),
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            anim.boneAnimations.push_back(boneAnim);
        }
        model.anims.push_back(std::move(anim));
    }    

    // uBones uniform buffer（100 个 mat4）
    const VkDeviceSize boneBufSize = sizeof(glm::mat4) * 100;
    if (CreateHostBuffer(boneBufSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                         nullptr, model.boneBuf, model.boneBufMem)) {
        // 初始化为单位矩阵
        void* mapped = nullptr;
        if (vkMapMemory(m_device, model.boneBufMem, 0, boneBufSize, 0, &mapped) == VK_SUCCESS) {
            glm::mat4* mats = (glm::mat4*)mapped;
            for (int i = 0; i < 100; ++i) mats[i] = glm::mat4(1.0f);
            vkUnmapMemory(m_device, model.boneBufMem);
        }
        // descriptor set（m_bonesSetLayout binding 0 = STORAGE_BUFFER）
        if (m_bonesDescPool && m_bonesSetLayout) {
            VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            dsai.descriptorPool = m_bonesDescPool;
            dsai.descriptorSetCount = 1;
            dsai.pSetLayouts = &m_bonesSetLayout;
            if (vkAllocateDescriptorSets(m_device, &dsai, &model.boneDescSet) == VK_SUCCESS) {
                VkDescriptorBufferInfo bufInfo{model.boneBuf, 0, boneBufSize};
                VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                write.dstSet = model.boneDescSet;
                write.dstBinding = 0;
                write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                write.descriptorCount = 1;
                write.pBufferInfo = &bufInfo;
                vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
            }
        }
    }

    auto [inserted, _] = m_models.emplace(relOrFullPath, std::move(model));
    return inserted->second.meshes.empty() ? nullptr : &inserted->second;
}
