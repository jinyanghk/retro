#include "Dx11ModelLoader.h"
#include "Dx11TextureCache.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <iostream>
#include <memory>
#include <cstddef>

Microsoft::WRL::ComPtr<ID3D11Device>        Dx11ModelLoader::s_device;
Microsoft::WRL::ComPtr<ID3D11DeviceContext> Dx11ModelLoader::s_context;

// 和 GL 版 ModelLoader.cpp 一样：存 importer 保 aiScene 生命周期
static std::vector<std::unique_ptr<Assimp::Importer>> g_dx11Importers;

void Dx11ModelLoader::Init(ID3D11Device* device, ID3D11DeviceContext* context) {
    s_device = device;
    s_context = context;
}

void Dx11ModelLoader::Shutdown() {
    g_dx11Importers.clear();
    s_context.Reset();
    s_device.Reset();
}

static void ExtractBoneWeightForVertices(std::vector<Vertex>& vertices,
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
        for (unsigned int weightIndex = 0; weightIndex < mesh->mBones[boneIndex]->mNumWeights; ++weightIndex) {
            int vertexId = weights[weightIndex].mVertexId;
            float weight = weights[weightIndex].mWeight;
            for (int i = 0; i < 4; ++i) {
                if (vertices[vertexId].weights[i] == 0.0f) {
                    vertices[vertexId].boneIDs[i] = boneID;
                    vertices[vertexId].weights[i] = weight;
                    break;
                }
            }
        }
    }
}

Dx11ModelData Dx11ModelLoader::LoadModel(const std::string& path,
                                         std::unordered_map<std::string, BoneInfo>& boneMap,
                                         int& boneCounter,
                                         std::vector<Animation>& outAnimations) {
    Dx11ModelData result;
    if (!s_device) return result;

    auto importer = std::make_unique<Assimp::Importer>();
    const aiScene* scene = importer->ReadFile(path,
        aiProcess_Triangulate
        | aiProcess_GenSmoothNormals
        | aiProcess_CalcTangentSpace
        | aiProcess_FlipUVs);
    if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode) {
        std::cerr << "[Dx11ModelLoader] Assimp error: " << importer->GetErrorString() << "\n";
        return result;
    }
    g_dx11Importers.push_back(std::move(importer));

    for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
        aiMesh* aMesh = scene->mMeshes[i];
        Dx11Mesh mesh;
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;

        for (unsigned int j = 0; j < aMesh->mNumVertices; j++) {
            Vertex v;
            v.position = glm::vec3(aMesh->mVertices[j].x, aMesh->mVertices[j].y, aMesh->mVertices[j].z);
            if (aMesh->mTextureCoords[0])
                v.uv = glm::vec2(aMesh->mTextureCoords[0][j].x, 1.0f - aMesh->mTextureCoords[0][j].y);
            else
                v.uv = glm::vec2(0.0f);
            if (aMesh->HasNormals())
                v.normal = glm::vec3(aMesh->mNormals[j].x, aMesh->mNormals[j].y, aMesh->mNormals[j].z);
            else
                v.normal = glm::vec3(0, 1, 0);
            if (aMesh->HasTangentsAndBitangents()) {
                v.tangent   = glm::vec3(aMesh->mTangents[j].x,   aMesh->mTangents[j].y,   aMesh->mTangents[j].z);
                v.bitangent = glm::vec3(aMesh->mBitangents[j].x, aMesh->mBitangents[j].y, aMesh->mBitangents[j].z);
            } else {
                v.tangent   = glm::vec3(1, 0, 0);
                v.bitangent = glm::vec3(0, 0, 1);
            }
            v.boneIDs = glm::ivec4(-1);
            v.weights = glm::vec4(0.0f);
            vertices.push_back(v);
        }
        ExtractBoneWeightForVertices(vertices, aMesh, scene, boneMap, boneCounter);

        for (unsigned int j = 0; j < aMesh->mNumFaces; j++) {
            aiFace face = aMesh->mFaces[j];
            for (unsigned int k = 0; k < face.mNumIndices; k++)
                indices.push_back(face.mIndices[k]);
        }

        // 材质贴图（和 GL 版一样读 BASE_COLOR / NORMALS）
        if (aMesh->mMaterialIndex >= 0) {
            aiMaterial* material = scene->mMaterials[aMesh->mMaterialIndex];
            aiString texPath;
            if (material->GetTexture(aiTextureType_BASE_COLOR, 0, &texPath) == AI_SUCCESS) {
                std::string uri = texPath.C_Str();
                if (!uri.empty() && uri[0] == '*') {
                    mesh.tex = nullptr;
                } else {
                    std::string finalPath = uri;
                    size_t pos;
                    while ((pos = finalPath.find("../")) != std::string::npos) finalPath.erase(pos, 3);
                    mesh.tex = Dx11TextureCache::GetTextureByPath(finalPath);
                }
            }
            aiString normalPath;
            if (material->GetTexture(aiTextureType_NORMALS, 0, &normalPath) == AI_SUCCESS) {
                std::string uri = normalPath.C_Str();
                std::string finalPath = uri;
                size_t pos;
                while ((pos = finalPath.find("../")) != std::string::npos) finalPath.erase(pos, 3);
                mesh.normalMap = Dx11TextureCache::GetTextureByPath(finalPath);
            }
        }

        // 上传 DX11 VB/IB
        D3D11_BUFFER_DESC bd{};
        bd.Usage = D3D11_USAGE_IMMUTABLE;
        bd.ByteWidth = (UINT)(vertices.size() * sizeof(Vertex));
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA sd{};
        sd.pSysMem = vertices.data();
        if (FAILED(s_device->CreateBuffer(&bd, &sd, &mesh.vb))) continue;

        D3D11_BUFFER_DESC ibd{};
        ibd.Usage = D3D11_USAGE_IMMUTABLE;
        ibd.ByteWidth = (UINT)(indices.size() * sizeof(unsigned int));
        ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA isd{};
        isd.pSysMem = indices.data();
        if (FAILED(s_device->CreateBuffer(&ibd, &isd, &mesh.ib))) continue;

        mesh.indexCount = (uint32_t)indices.size();
        result.meshes.push_back(std::move(mesh));
    }

    // 动画解析（照抄 GL 版）
    for (unsigned int i = 0; i < scene->mNumAnimations; i++) {
        aiAnimation* aiAnim = scene->mAnimations[i];
        Animation anim;
        anim.name = aiAnim->mName.C_Str();
        double ticksPerSecond = aiAnim->mTicksPerSecond != 0.0 ? aiAnim->mTicksPerSecond : 25.0;
        anim.duration = (float)(aiAnim->mDuration / ticksPerSecond);
        for (unsigned int j = 0; j < aiAnim->mNumChannels; j++) {
            aiNodeAnim* channel = aiAnim->mChannels[j];
            BoneAnimation boneAnim;
            boneAnim.name = channel->mNodeName.C_Str();
            for (unsigned int k = 0; k < channel->mNumPositionKeys; k++) {
                auto& key = channel->mPositionKeys[k];
                boneAnim.positions.push_back({ (float)(key.mTime / ticksPerSecond),
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            for (unsigned int k = 0; k < channel->mNumRotationKeys; k++) {
                auto& key = channel->mRotationKeys[k];
                boneAnim.rotations.push_back({ (float)(key.mTime / ticksPerSecond),
                    glm::quat(key.mValue.w, key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            for (unsigned int k = 0; k < channel->mNumScalingKeys; k++) {
                auto& key = channel->mScalingKeys[k];
                boneAnim.scales.push_back({ (float)(key.mTime / ticksPerSecond),
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            anim.boneAnimations.push_back(boneAnim);
        }
        outAnimations.push_back(anim);
    }

    result.scene = scene;
    return result;
}

std::vector<Dx11Mesh> Dx11ModelLoader::LoadStaticModel(const std::string& path) {
    std::unordered_map<std::string, BoneInfo> dummy;
    int dummyCounter = 0;
    std::vector<Animation> dummyAnims;
    return LoadModel(path, dummy, dummyCounter, dummyAnims).meshes;
}