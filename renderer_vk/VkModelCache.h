// renderer_vk/VkModelCache.h
#pragma once
#include <vulkan/vulkan.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <assimp/scene.h> // 保证 aiScene 可见

struct Vertex {
    glm::vec3 position;
    glm::vec2 uv;
    glm::ivec4 boneIDs;
    glm::vec4 weights;
    glm::vec3 normal;       
    glm::vec3 tangent;      
    glm::vec3 bitangent;    
};

struct Mesh {
    unsigned int VAO = 0, VBO = 0, EBO = 0;
    unsigned int indexCount = 0;
    unsigned int textureID = 0;
    unsigned int normalMapID = 0;  
};

struct BoneInfo {
    int id;
    glm::mat4 offset;
};

struct KeyPosition { float time; glm::vec3 value; };
struct KeyRotation { float time; glm::quat value; };
struct KeyScale    { float time; glm::vec3 value; };

struct BoneAnimation {
    std::string name;
    std::vector<KeyPosition> positions;
    std::vector<KeyRotation> rotations;
    std::vector<KeyScale>    scales;
};

struct Animation {
    std::string name;
    float duration;
    std::vector<BoneAnimation> boneAnimations;
};

class VkTextureCache;

struct VkSubMesh {
    VkBuffer        vb          = VK_NULL_HANDLE;
    VkDeviceMemory  vbMem       = VK_NULL_HANDLE;
    VkBuffer        ib          = VK_NULL_HANDLE;
    VkDeviceMemory  ibMem       = VK_NULL_HANDLE;
    uint32_t        indexCount  = 0;
    VkDescriptorSet texDescSet  = VK_NULL_HANDLE;
    bool            hasTexture  = false;
};

struct VkLoadedModel {
    std::vector<VkSubMesh> meshes;
    glm::vec3 bboxMin, bboxMax;
    // 新增：
    std::unordered_map<std::string, BoneInfo> boneMap;
    int boneCounter = 0;
    std::vector<Animation> anims;
    const aiScene* scene = nullptr;
    // 每模型一个 uBones buffer + descriptor set
    VkBuffer boneBuf = VK_NULL_HANDLE;
    VkDeviceMemory boneBufMem = VK_NULL_HANDLE;
    VkDescriptorSet boneDescSet = VK_NULL_HANDLE;
};

class VkModelCache {
public:
    void VkModelCache::Init(VkPhysicalDevice physDev, VkDevice device, VkTextureCache* texCache,
                        VkDescriptorSetLayout bonesSetLayout);
    void Shutdown();

    void SetGameRoot(const std::string& root);
    const VkLoadedModel* GetModel(const std::string& relOrFullPath);

private:
    uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props);
    bool CreateHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                          const void* srcData, VkBuffer& buf, VkDeviceMemory& mem);

    VkPhysicalDevice m_physDev = VK_NULL_HANDLE;
    VkDevice         m_device = VK_NULL_HANDLE;
    VkTextureCache*  m_texCache = nullptr;
    VkDescriptorSetLayout m_bonesSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool      m_bonesDescPool  = VK_NULL_HANDLE;
    std::string      m_gameRoot;

    std::unordered_map<std::string, VkLoadedModel> m_models;
};
