// renderer_vk/VkTextureCache.h
#pragma once
#include <vulkan/vulkan.h>
#include <string>
#include <vector>
#include <unordered_map>

struct VkTexture {
    VkImage         image         = VK_NULL_HANDLE;
    VkDeviceMemory  memory        = VK_NULL_HANDLE;
    VkImageView     view          = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    uint32_t        mipLevels     = 1;
};

class VkTextureCache {
public:
    bool Init(VkPhysicalDevice physDev, VkDevice device, VkQueue graphicsQueue,
              VkCommandPool cmdPool, VkDescriptorSetLayout setLayout);
    void Shutdown();

    void SetGameRoot(const std::string& root);

    VkDescriptorSet GetMaterialDescriptor(const std::string& materialName);
    VkDescriptorSet GetTextureByPathDescriptor(const std::string& relOrFullPath);
    VkTexture GetCubemap(const std::vector<std::string>& faceRelPaths);
private:
    VkTexture CreateTextureFromRGBA(const unsigned char* pixels, int w, int h);
    VkTexture CreateCheckerTexture(const std::string& seedName);
    uint32_t  FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props);
    VkCommandBuffer BeginSingleTimeCommands();
    void EndSingleTimeCommands(VkCommandBuffer cmd);

    VkPhysicalDevice      m_physDev       = VK_NULL_HANDLE;
    VkDevice              m_device        = VK_NULL_HANDLE;
    VkQueue               m_graphicsQueue = VK_NULL_HANDLE;
    VkCommandPool         m_cmdPool       = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_setLayout     = VK_NULL_HANDLE;
    VkDescriptorPool      m_descPool      = VK_NULL_HANDLE;
    VkSampler             m_sampler       = VK_NULL_HANDLE;
    std::string           m_gameRoot;

    std::unordered_map<std::string, VkTexture> m_cache;
};
