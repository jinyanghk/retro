// renderer_vk/VkModelCache.h
#pragma once
#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>
#include <vector>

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
    glm::vec3 bboxMin{0.0f};
    glm::vec3 bboxMax{0.0f};
};

class VkModelCache {
public:
    void Init(VkPhysicalDevice physDev, VkDevice device, VkTextureCache* texCache);
    void Shutdown();

    void SetGameRoot(const std::string& root) { m_gameRoot = root; }
    const VkLoadedModel* GetModel(const std::string& relOrFullPath);

private:
    uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props);
    bool CreateHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                          const void* srcData, VkBuffer& buf, VkDeviceMemory& mem);

    VkPhysicalDevice m_physDev  = VK_NULL_HANDLE;
    VkDevice         m_device   = VK_NULL_HANDLE;
    VkTextureCache*  m_texCache = nullptr;
    std::string      m_gameRoot;

    std::unordered_map<std::string, VkLoadedModel> m_models;
};
