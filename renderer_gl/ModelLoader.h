// src/assets/ModelLoader.h
#pragma once
#include <string>
#include <vector>
#include <unordered_map>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <assimp/scene.h> // 保证 aiScene 可见

#include "RetroAPI.h"

struct RETRO_API Vertex {
    glm::vec3 position;
    glm::vec2 uv;
    glm::ivec4 boneIDs;
    glm::vec4 weights;
    glm::vec3 normal;       
    glm::vec3 tangent;      
    glm::vec3 bitangent;    
};

struct RETRO_API Mesh {
    unsigned int VAO = 0, VBO = 0, EBO = 0;
    unsigned int indexCount = 0;
    unsigned int textureID = 0;
    unsigned int normalMapID = 0;  
};

struct RETRO_API BoneInfo {
    int id;
    glm::mat4 offset;
};

struct RETRO_API KeyPosition { float time; glm::vec3 value; };
struct RETRO_API KeyRotation { float time; glm::quat value; };
struct RETRO_API KeyScale    { float time; glm::vec3 value; };

struct RETRO_API BoneAnimation {
    std::string name;
    std::vector<KeyPosition> positions;
    std::vector<KeyRotation> rotations;
    std::vector<KeyScale>    scales;
};

struct RETRO_API Animation {
    std::string name;
    float duration;
    std::vector<BoneAnimation> boneAnimations;
};

// 👈 新增：用于安全返回 Mesh 和 场景指针
struct RETRO_API LoadedModelData {
    std::vector<Mesh> meshes;
    const aiScene* scene = nullptr;
};

class RETRO_API ModelLoader {
public:
    // 👈 去掉了 s_importer 和 s_scene 静态成员，彻底告别单例冲突
    static LoadedModelData LoadModel(const std::string& path, 
                                     std::unordered_map<std::string, BoneInfo>& boneMap, 
                                     int& boneCounter,
                                     std::vector<Animation>& outAnimations);
    // 👈 新增：专门加载纯动画 glTF (如 monk_animations.gltf / male_shared.gltf)
    static bool LoadAnimations(const std::string& path, 
                               std::vector<Animation>& outAnimations);                                     
    // 保持静态模型接口不变
    static std::vector<Mesh> LoadStaticModel(const std::string& path);                                    
};