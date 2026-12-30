#include "ModelLoader.h"
#include "TextureCache.h"

#include <GL/glew.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <iostream>
#include <memory>

// 👈 用 vector 管理所有的 importer，确保 aiScene 永远不会被意外释放
static std::vector<std::unique_ptr<Assimp::Importer>> g_importers;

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
            newBoneInfo.offset = glm::mat4(1.0f);
            aiMatrix4x4 m = mesh->mBones[boneIndex]->mOffsetMatrix;
            newBoneInfo.offset = glm::mat4(
                m.a1, m.b1, m.c1, m.d1,
                m.a2, m.b2, m.c2, m.d2,
                m.a3, m.b3, m.c3, m.d3,
                m.a4, m.b4, m.c4, m.d4
            );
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

LoadedModelData ModelLoader::LoadModel(const std::string& path, 
                                       std::unordered_map<std::string, BoneInfo>& boneMap, 
                                       int& boneCounter,
                                       std::vector<Animation>& outAnimations) {
    LoadedModelData result;
    
    // 创建新的 importer
    auto importer = std::make_unique<Assimp::Importer>();
    const aiScene* scene = importer->ReadFile(path, 
        aiProcess_Triangulate 
        | aiProcess_GenSmoothNormals
        | aiProcess_CalcTangentSpace
        | aiProcess_FlipUVs); 
    
    if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode) {
        std::cerr << "[ModelLoader] Assimp error: " << importer->GetErrorString() << std::endl;
        return result;
    }

    // 把 importer 存起来，保证其 scene 生命周期跟程序一致
    g_importers.push_back(std::move(importer));

    for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
        aiMesh* aMesh = scene->mMeshes[i];
        Mesh mesh;
        
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;

        for (unsigned int j = 0; j < aMesh->mNumVertices; j++) {
            Vertex v;
            v.position = glm::vec3(aMesh->mVertices[j].x, aMesh->mVertices[j].y, aMesh->mVertices[j].z);
            
            if (aMesh->mTextureCoords[0]) {
                // 如果你的模型贴图上下颠倒，把 1.0f - 去掉
                v.uv = glm::vec2(aMesh->mTextureCoords[0][j].x, 1.0f - aMesh->mTextureCoords[0][j].y);
            } else {
                v.uv = glm::vec2(0.0f);
            }

            if (aMesh->HasNormals()) {
                v.normal = glm::vec3(aMesh->mNormals[j].x, aMesh->mNormals[j].y, aMesh->mNormals[j].z);
            } else {
                v.normal = glm::vec3(0, 1, 0);
            }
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
            for (unsigned int k = 0; k < face.mNumIndices; k++) {
                indices.push_back(face.mIndices[k]);
            }
        }

        if (aMesh->mMaterialIndex >= 0) {
            aiMaterial* material = scene->mMaterials[aMesh->mMaterialIndex];
            aiString texPath;
            
            // 读取 baseColor
            if (material->GetTexture(aiTextureType_BASE_COLOR, 0, &texPath) == AI_SUCCESS) {
                std::string uri = texPath.C_Str();
                if (!uri.empty() && uri[0] == '*') {
                    mesh.textureID = 0; 
                } else {
                    std::string finalPath = uri;
                    size_t pos = 0;
                    while ((pos = finalPath.find("../")) != std::string::npos) {
                        finalPath.erase(pos, 3);
                    }
                    mesh.textureID = TextureCache::GetTextureByPath(finalPath);
                }
            } else {
                mesh.textureID = 0;
            }

            // 读取 normalMap
            aiString normalPath;
            if (material->GetTexture(aiTextureType_NORMALS, 0, &normalPath) == AI_SUCCESS) {
                std::string uri = normalPath.C_Str();
                std::string finalPath = uri;
                size_t pos = 0;
                while ((pos = finalPath.find("../")) != std::string::npos) {
                    finalPath.erase(pos, 3);
                }
                mesh.normalMapID = TextureCache::GetTextureByPath(finalPath);
            } else {
                mesh.normalMapID = 0;
            }
        }

        glGenVertexArrays(1, &mesh.VAO);
        glGenBuffers(1, &mesh.VBO);
        glGenBuffers(1, &mesh.EBO);

        glBindVertexArray(mesh.VAO);
        glBindBuffer(GL_ARRAY_BUFFER, mesh.VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

        // 属性位置必须与你的 Shader 匹配
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, position));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
        glEnableVertexAttribArray(2); 
        glVertexAttribIPointer(2, 4, GL_INT, sizeof(Vertex), (void*)offsetof(Vertex, boneIDs));
        glEnableVertexAttribArray(3); 
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, weights));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, tangent));
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, bitangent));

        mesh.indexCount = indices.size();
        result.meshes.push_back(mesh);
    }

    // 解析动画
    for (unsigned int i = 0; i < scene->mNumAnimations; i++) {
        aiAnimation* aiAnim = scene->mAnimations[i];
        Animation anim;
        anim.name = aiAnim->mName.C_Str();
        double ticksPerSecond = aiAnim->mTicksPerSecond != 0.0 ? aiAnim->mTicksPerSecond : 25.0;
        anim.duration = aiAnim->mDuration / ticksPerSecond;

        for (unsigned int j = 0; j < aiAnim->mNumChannels; j++) {
            aiNodeAnim* channel = aiAnim->mChannels[j];
            BoneAnimation boneAnim;
            boneAnim.name = channel->mNodeName.C_Str();

            for (unsigned int k = 0; k < channel->mNumPositionKeys; k++) {
                auto& key = channel->mPositionKeys[k];
                boneAnim.positions.push_back({ (float)(key.mTime / ticksPerSecond), glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            for (unsigned int k = 0; k < channel->mNumRotationKeys; k++) {
                auto& key = channel->mRotationKeys[k];
                boneAnim.rotations.push_back({ (float)(key.mTime / ticksPerSecond), glm::quat(key.mValue.w, key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            for (unsigned int k = 0; k < channel->mNumScalingKeys; k++) {
                auto& key = channel->mScalingKeys[k];
                boneAnim.scales.push_back({ (float)(key.mTime / ticksPerSecond), glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z) });
            }
            anim.boneAnimations.push_back(boneAnim);
        }
        outAnimations.push_back(anim);
    }

    result.scene = scene; // 👈 安全返回
    return result;
}

std::vector<Mesh> ModelLoader::LoadStaticModel(const std::string& path) {
    std::unordered_map<std::string, BoneInfo> dummyBoneMap;
    int dummyBoneCounter = 0;
    std::vector<Animation> dummyAnims;
    return LoadModel(path, dummyBoneMap, dummyBoneCounter, dummyAnims).meshes;
}

static void ParseSceneAnimations(const aiScene* scene, std::vector<Animation>& outAnimations) {
    for (unsigned int i = 0; i < scene->mNumAnimations; i++) {
        aiAnimation* aiAnim = scene->mAnimations[i];
        Animation anim;
        anim.name = aiAnim->mName.C_Str();
        double ticksPerSecond = aiAnim->mTicksPerSecond != 0.0 ? aiAnim->mTicksPerSecond : 25.0;
        anim.duration = static_cast<float>(aiAnim->mDuration / ticksPerSecond);

        for (unsigned int j = 0; j < aiAnim->mNumChannels; j++) {
            aiNodeAnim* channel = aiAnim->mChannels[j];
            BoneAnimation boneAnim;
            boneAnim.name = channel->mNodeName.C_Str();

            boneAnim.positions.reserve(channel->mNumPositionKeys);
            for (unsigned int k = 0; k < channel->mNumPositionKeys; k++) {
                auto& key = channel->mPositionKeys[k];
                boneAnim.positions.push_back({
                    (float)(key.mTime / ticksPerSecond),
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z)
                });
            }

            boneAnim.rotations.reserve(channel->mNumRotationKeys);
            for (unsigned int k = 0; k < channel->mNumRotationKeys; k++) {
                auto& key = channel->mRotationKeys[k];
                boneAnim.rotations.push_back({
                    (float)(key.mTime / ticksPerSecond),
                    glm::quat(key.mValue.w, key.mValue.x, key.mValue.y, key.mValue.z)
                });
            }

            boneAnim.scales.reserve(channel->mNumScalingKeys);
            for (unsigned int k = 0; k < channel->mNumScalingKeys; k++) {
                auto& key = channel->mScalingKeys[k];
                boneAnim.scales.push_back({
                    (float)(key.mTime / ticksPerSecond),
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z)
                });
            }

            anim.boneAnimations.push_back(std::move(boneAnim));
        }
        outAnimations.push_back(std::move(anim));
    }
}

bool ModelLoader::LoadAnimations(const std::string& path, std::vector<Animation>& outAnimations) {
    // 纯动画数据已深拷贝到 std::vector<Animation>，无需存入 g_importers 长期占用内存
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(path, 0);

    // 注意：纯动画 glTF 没有 Mesh 时，Assimp 可能会标记 AI_SCENE_FLAGS_INCOMPLETE，所以这里只检查 scene 和 mNumAnimations
    if (!scene || scene->mNumAnimations == 0) {
        std::cerr << "[ModelLoader] Failed to load animations from " << path
                  << " (" << importer.GetErrorString() << ")" << std::endl;
        return false;
    }

    size_t before = outAnimations.size();
    ParseSceneAnimations(scene, outAnimations);
    std::cout << "[ModelLoader] Loaded " << (outAnimations.size() - before)
              << " animation(s) from " << path << std::endl;
    return true;
}

