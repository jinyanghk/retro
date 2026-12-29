// renderer_vk/VkTextureCache.cpp
#include "VkTextureCache.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>
#include <array>

bool VkTextureCache::Init(VkPhysicalDevice physDev, VkDevice device, VkQueue graphicsQueue,
                          VkCommandPool cmdPool, VkDescriptorSetLayout setLayout) {
    m_physDev       = physDev;
    m_device        = device;
    m_graphicsQueue = graphicsQueue;
    m_cmdPool       = cmdPool;
    m_setLayout     = setLayout;

    VkDescriptorPoolSize poolSize{};
    poolSize.type            = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = 1024;

    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes    = &poolSize;
    poolInfo.maxSets       = 1024;
    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descPool) != VK_SUCCESS) {
        return false;
    }

    VkSamplerCreateInfo sampInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampInfo.magFilter        = VK_FILTER_LINEAR;
    sampInfo.minFilter        = VK_FILTER_LINEAR;
    sampInfo.mipmapMode       = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampInfo.addressModeU     = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampInfo.addressModeV     = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampInfo.addressModeW     = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampInfo.maxLod           = 16.0f;
    sampInfo.borderColor      = VK_BORDER_COLOR_INT_OPAQUE_BLACK;

    return vkCreateSampler(m_device, &sampInfo, nullptr, &m_sampler) == VK_SUCCESS;
}

void VkTextureCache::Shutdown() {
    if (m_device == VK_NULL_HANDLE) return;

    for (auto& kv : m_cache) {
        if (kv.second.view)   vkDestroyImageView(m_device, kv.second.view, nullptr);
        if (kv.second.image)  vkDestroyImage(m_device, kv.second.image, nullptr);
        if (kv.second.memory) vkFreeMemory(m_device, kv.second.memory, nullptr);
    }
    m_cache.clear();

    if (m_sampler)  { vkDestroySampler(m_device, m_sampler, nullptr); m_sampler = VK_NULL_HANDLE; }
    if (m_descPool) { vkDestroyDescriptorPool(m_device, m_descPool, nullptr); m_descPool = VK_NULL_HANDLE; }
}

uint32_t VkTextureCache::FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) {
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

VkCommandBuffer VkTextureCache::BeginSingleTimeCommands() {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandPool        = m_cmdPool;
    ai.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(m_device, &ai, &cmd);

    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    return cmd;
}

void VkTextureCache::EndSingleTimeCommands(VkCommandBuffer cmd) {
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers    = &cmd;

    vkQueueSubmit(m_graphicsQueue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_graphicsQueue);
    vkFreeCommandBuffers(m_device, m_cmdPool, 1, &cmd);
}

VkTexture VkTextureCache::CreateTextureFromRGBA(const unsigned char* pixels, int w, int h) {
    VkTexture tex{};
    tex.mipLevels = static_cast<uint32_t>(std::floor(std::log2(std::max(w, h)))) + 1;

    VkDeviceSize imageSize = static_cast<VkDeviceSize>(w) * h * 4;

    // 1. Staging buffer
    VkBuffer stagingBuf = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;

    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size        = imageSize;
    bci.usage       = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    vkCreateBuffer(m_device, &bci, nullptr, &stagingBuf);

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(m_device, stagingBuf, &req);

    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize  = req.size;
    mai.memoryTypeIndex = FindMemoryType(req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    vkAllocateMemory(m_device, &mai, nullptr, &stagingMem);
    vkBindBufferMemory(m_device, stagingBuf, stagingMem, 0);

    void* mapped = nullptr;
    vkMapMemory(m_device, stagingMem, 0, imageSize, 0, &mapped);
    std::memcpy(mapped, pixels, imageSize);
    vkUnmapMemory(m_device, stagingMem);

    // 2. Device-local VkImage with mipmaps
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent        = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    ici.mipLevels     = tex.mipLevels;
    ici.arrayLayers   = 1;
    ici.samples       = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ici.usage         = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    vkCreateImage(m_device, &ici, nullptr, &tex.image);

    vkGetImageMemoryRequirements(m_device, tex.image, &req);
    mai.allocationSize  = req.size;
    mai.memoryTypeIndex = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkAllocateMemory(m_device, &mai, nullptr, &tex.memory);
    vkBindImageMemory(m_device, tex.image, tex.memory, 0);

    // 3. Copy staging -> mip 0 & generate mipmaps
    VkCommandBuffer cmd = BeginSingleTimeCommands();

    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.image                           = tex.image;
    barrier.srcQueueFamilyIndex             = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex             = VK_QUEUE_FAMILY_IGNORED;
    barrier.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount     = 1;
    barrier.subresourceRange.baseMipLevel   = 0;
    barrier.subresourceRange.levelCount     = tex.mipLevels;
    barrier.oldLayout                       = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout                       = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcAccessMask                   = 0;
    barrier.dstAccessMask                   = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent      = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    vkCmdCopyBufferToImage(cmd, stagingBuf, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    int32_t mipW = w, mipH = h;
    for (uint32_t i = 1; i < tex.mipLevels; ++i) {
        barrier.subresourceRange.baseMipLevel = i - 1;
        barrier.subresourceRange.levelCount   = 1;
        barrier.oldLayout                     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout                     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcAccessMask                 = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask                 = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkImageBlit blit{};
        blit.srcOffsets[1]                 = {mipW, mipH, 1};
        blit.srcSubresource                = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1};
        blit.dstOffsets[1]                 = {mipW > 1 ? mipW / 2 : 1, mipH > 1 ? mipH / 2 : 1, 1};
        blit.dstSubresource                = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};

        vkCmdBlitImage(cmd, tex.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

        barrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout     = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);

        if (mipW > 1) mipW /= 2;
        if (mipH > 1) mipH /= 2;
    }

    barrier.subresourceRange.baseMipLevel = tex.mipLevels - 1;
    barrier.subresourceRange.levelCount   = 1;
    barrier.oldLayout                     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout                     = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask                 = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask                 = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    EndSingleTimeCommands(cmd);

    vkDestroyBuffer(m_device, stagingBuf, nullptr);
    vkFreeMemory(m_device, stagingMem, nullptr);

    // 4. ImageView + DescriptorSet
    VkImageViewCreateInfo ivci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    ivci.image            = tex.image;
    ivci.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format           = VK_FORMAT_R8G8B8A8_UNORM;
    ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tex.mipLevels, 0, 1};
    vkCreateImageView(m_device, &ivci, nullptr, &tex.view);

    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsai.descriptorPool     = m_descPool;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts        = &m_setLayout;
    vkAllocateDescriptorSets(m_device, &dsai, &tex.descriptorSet);

    VkDescriptorImageInfo imgInfo{};
    imgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imgInfo.imageView   = tex.view;
    imgInfo.sampler     = m_sampler;

    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet          = tex.descriptorSet;
    write.dstBinding      = 0;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.descriptorCount = 1;
    write.pImageInfo      = &imgInfo;
    vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);

    return tex;
}

VkTexture VkTextureCache::CreateCheckerTexture(const std::string& seedName) {
    uint32_t hash = 0;
    for (char c : seedName) hash = hash * 131 + static_cast<uint8_t>(c);
    float r = 0.45f + ((hash & 0xFF) / 255.0f) * 0.25f;
    float g = 0.45f + (((hash >> 8) & 0xFF) / 255.0f) * 0.25f;
    float b = 0.45f + (((hash >> 16) & 0xFF) / 255.0f) * 0.25f;

    const int SZ = 64;
    std::vector<uint8_t> pix(SZ * SZ * 4);
    for (int y = 0; y < SZ; ++y) {
        for (int x = 0; x < SZ; ++x) {
            bool checker = ((x / 16) + (y / 16)) & 1;
            float k = checker ? 1.0f : 0.78f;
            int idx = (y * SZ + x) * 4;
            pix[idx + 0] = static_cast<uint8_t>(r * k * 255);
            pix[idx + 1] = static_cast<uint8_t>(g * k * 255);
            pix[idx + 2] = static_cast<uint8_t>(b * k * 255);
            pix[idx + 3] = 255;
        }
    }
    return CreateTextureFromRGBA(pix.data(), SZ, SZ);
}

VkDescriptorSet VkTextureCache::GetMaterialDescriptor(const std::string& materialName) {
    auto it = m_cache.find(materialName);
    if (it != m_cache.end()) return it->second.descriptorSet;

    std::string lowerMat = materialName;
    std::transform(lowerMat.begin(), lowerMat.end(), lowerMat.begin(), ::tolower);
    std::replace(lowerMat.begin(), lowerMat.end(), '\\', '/');

    std::string path = m_gameRoot + "materials/" + lowerMat;
    if (lowerMat.find(".png") == std::string::npos &&
        lowerMat.find(".tga") == std::string::npos &&
        lowerMat.find(".dds") == std::string::npos) {
        path += ".png";
    }

    int w = 0, h = 0, ch = 0;
    stbi_set_flip_vertically_on_load(false);
    unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &ch, 4);

    VkTexture tex{};
    if (pixels) {
        tex = CreateTextureFromRGBA(pixels, w, h);
        stbi_image_free(pixels);
    } else {
        tex = CreateCheckerTexture(materialName);
    }

    m_cache[materialName] = tex;
    return tex.descriptorSet;
}

VkDescriptorSet VkTextureCache::GetTextureByPathDescriptor(const std::string& relOrFullPath) {
    auto it = m_cache.find(relOrFullPath);
    if (it != m_cache.end()) return it->second.descriptorSet;

    std::string normalized = relOrFullPath;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');

    if (!m_gameRoot.empty() && normalized.find(m_gameRoot) == 0) {
        std::string tail = normalized.substr(m_gameRoot.size());
        std::transform(tail.begin(), tail.end(), tail.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        normalized = m_gameRoot + tail;
    } else {
        std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    }

    std::string realPath = normalized;
    if (!m_gameRoot.empty() && realPath.find(m_gameRoot) != 0) {
        realPath = m_gameRoot + normalized;
    }

    int w = 0, h = 0, ch = 0;
    stbi_set_flip_vertically_on_load(false);
    unsigned char* pixels = stbi_load(realPath.c_str(), &w, &h, &ch, 4);

    VkTexture tex{};
    if (pixels) {
        tex = CreateTextureFromRGBA(pixels, w, h);
        stbi_image_free(pixels);
    } else {
        tex = CreateCheckerTexture(relOrFullPath);
    }

    m_cache[relOrFullPath] = tex;
    return tex.descriptorSet;
}

void VkTextureCache::SetGameRoot(const std::string& root) {
    m_gameRoot = root;
    std::replace(m_gameRoot.begin(), m_gameRoot.end(), '\\', '/');
}

// VkTextureCache.cpp 末尾加（需要 #include <array>）
VkTexture VkTextureCache::GetCubemap(const std::vector<std::string>& faceRelPaths) {
    VkTexture tex{};
    tex.mipLevels = 1;
    if (faceRelPaths.size() != 6) return tex;

    const int S = 256; // 和 GL 一致或按实际图
    int w = 0, h = 0, ch = 0;
    std::vector<unsigned char> all;
    all.reserve((size_t)S * S * 4 * 6);
    for (int i = 0; i < 6; ++i) {
        std::string p = faceRelPaths[i];
        std::replace(p.begin(), p.end(), '\\', '/');
        if (!m_gameRoot.empty() && p.find(m_gameRoot) != 0) p = m_gameRoot + p;
        stbi_set_flip_vertically_on_load(false);
        unsigned char* px = stbi_load(p.c_str(), &w, &h, &ch, 4);
        if (!px) {
            std::cerr << "[VkTextureCache] cubemap face missing: " << p << "\n";
            return tex;
        }
        // 统一尺寸：若第一张不是 S，后面按实际 w/h 用；这里简单起见要求 6 张同尺寸
        if (i == 0) { /* w,h 记录 */ }
        all.insert(all.end(), px, px + (size_t)w * h * 4);
        stbi_image_free(px);
    }
    int faceW = w, faceH = h;
    VkDeviceSize imageSize = (VkDeviceSize)faceW * faceH * 4 * 6;

    // staging
    VkBuffer stagingBuf = VK_NULL_HANDLE; VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = imageSize; bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT; bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    vkCreateBuffer(m_device, &bci, nullptr, &stagingBuf);
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(m_device, stagingBuf, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = FindMemoryType(req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    vkAllocateMemory(m_device, &mai, nullptr, &stagingMem);
    vkBindBufferMemory(m_device, stagingBuf, stagingMem, 0);
    void* mapped = nullptr;
    vkMapMemory(m_device, stagingMem, 0, imageSize, 0, &mapped);
    std::memcpy(mapped, all.data(), imageSize);
    vkUnmapMemory(m_device, stagingMem);

    // cubemap image
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = {(uint32_t)faceW, (uint32_t)faceH, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 6;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    vkCreateImage(m_device, &ici, nullptr, &tex.image);

    vkGetImageMemoryRequirements(m_device, tex.image, &req);
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkAllocateMemory(m_device, &mai, nullptr, &tex.memory);
    vkBindImageMemory(m_device, tex.image, tex.memory, 0);

    VkCommandBuffer cmd = BeginSingleTimeCommands();
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.image = tex.image;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 6};
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy regions[6]{};
    for (int i = 0; i < 6; ++i) {
        regions[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, (uint32_t)i, 1};
        regions[i].imageExtent = {(uint32_t)faceW, (uint32_t)faceH, 1};
        regions[i].bufferOffset = (VkDeviceSize)i * faceW * faceH * 4;
    }
    vkCmdCopyBufferToImage(cmd, stagingBuf, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 6, regions);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    EndSingleTimeCommands(cmd);

    vkDestroyBuffer(m_device, stagingBuf, nullptr);
    vkFreeMemory(m_device, stagingMem, nullptr);

    VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    iv.image = tex.image;
    iv.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
    iv.format = VK_FORMAT_R8G8B8A8_UNORM;
    iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 6};
    vkCreateImageView(m_device, &iv, nullptr, &tex.view);

    // descriptor：和 2D 共用 m_setLayout（binding 0 sampler），但 sampler 用 repeat/clamp 均可
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsai.descriptorPool = m_descPool;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &m_setLayout;
    vkAllocateDescriptorSets(m_device, &dsai, &tex.descriptorSet);

    VkDescriptorImageInfo imgInfo{};
    imgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imgInfo.imageView = tex.view;
    imgInfo.sampler = m_sampler;
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = tex.descriptorSet;
    write.dstBinding = 0;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.descriptorCount = 1;
    write.pImageInfo = &imgInfo;
    vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
    return tex;
}