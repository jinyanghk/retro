// renderer_vk/Renderer.cpp
#include "IRenderer.h"
#include "IConsole.h"
#include "RetroAPI.h"

#ifdef _MSC_VER
#include "SDL.h"
#include "SDL_vulkan.h"
#else
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#endif

#include <vulkan/vulkan.h>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <vector>

class VkRendererImpl : public IRenderer {
public:
    bool Init(void* sdlWindow) override {
        m_window = static_cast<SDL_Window*>(sdlWindow);
        if (!m_window) return false;

        if (!CreateInstance()) return false;
        if (!SDL_Vulkan_CreateSurface(m_window, m_instance, &m_surface)) {
            std::cerr << "[VkRenderer] SDL_Vulkan_CreateSurface failed: " << SDL_GetError() << "\n";
            return false;
        }
        if (!PickPhysicalDevice()) return false;
        if (!CreateLogicalDevice()) return false;
        if (!CreateSwapchain()) return false;
        if (!CreateCommandPoolAndBuffers()) return false;
        if (!CreateSyncObjects()) return false;

        std::cout << "[VkRenderer] Vulkan initialized successfully.\n";
        return true;
    }

    void Shutdown() override {
        if (m_device != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(m_device);
        }
        for (size_t i = 0; i < kMaxFramesInFlight; ++i) {
            if (m_renderFinishedSem[i]) vkDestroySemaphore(m_device, m_renderFinishedSem[i], nullptr);
            if (m_imageAvailableSem[i]) vkDestroySemaphore(m_device, m_imageAvailableSem[i], nullptr);
            if (m_inFlightFences[i])    vkDestroyFence(m_device, m_inFlightFences[i], nullptr);
        }
        if (m_cmdPool) vkDestroyCommandPool(m_device, m_cmdPool, nullptr);
        CleanupSwapchain();
        if (m_device)   vkDestroyDevice(m_device, nullptr);
        if (m_surface)  vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
        if (m_instance) vkDestroyInstance(m_instance, nullptr);

        m_device   = VK_NULL_HANDLE;
        m_surface  = VK_NULL_HANDLE;
        m_instance = VK_NULL_HANDLE;
    }

    void SetGameRoot(const char* gameRoot) override {
        m_gameRoot = gameRoot ? gameRoot : "";
    }

    void SetConsole(IConsole* console) override {
        m_console = console;
    }

    void BeginFrame(int width, int height) override {
        if (width <= 0 || height <= 0) {
            m_minimized = true;
            return;
        }
        m_minimized = false;

        vkWaitForFences(m_device, 1, &m_inFlightFences[m_currentFrame], VK_TRUE, UINT64_MAX);

        VkResult res = vkAcquireNextImageKHR(
            m_device, m_swapchain, UINT64_MAX,
            m_imageAvailableSem[m_currentFrame], VK_NULL_HANDLE, &m_imageIndex);

        if (res == VK_ERROR_OUT_OF_DATE_KHR) {
            RecreateSwapchain();
            m_minimized = true;
            return;
        }

        vkResetFences(m_device, 1, &m_inFlightFences[m_currentFrame]);

        VkCommandBuffer cmd = m_cmdBuffers[m_currentFrame];
        vkResetCommandBuffer(cmd, 0);

        VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(cmd, &beginInfo);

        // Transition swapchain image UNDEFINED -> TRANSFER_DST_OPTIMAL for clear test
        TransitionImage(cmd, m_swapchainImages[m_imageIndex],
                        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        0, VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        VkClearColorValue clearColor = {{0.08f, 0.16f, 0.24f, 1.0f}};
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, m_swapchainImages[m_imageIndex],
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearColor, 1, &range);
    }

    void EndFrame() override {
        if (m_minimized) return;

        VkCommandBuffer cmd = m_cmdBuffers[m_currentFrame];

        // Transition swapchain image TRANSFER_DST_OPTIMAL -> PRESENT_SRC_KHR
        TransitionImage(cmd, m_swapchainImages[m_imageIndex],
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_ACCESS_TRANSFER_WRITE_BIT, 0,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);

        vkEndCommandBuffer(cmd);

        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submitInfo.waitSemaphoreCount   = 1;
        submitInfo.pWaitSemaphores      = &m_imageAvailableSem[m_currentFrame];
        submitInfo.pWaitDstStageMask    = &waitStage;
        submitInfo.commandBufferCount   = 1;
        submitInfo.pCommandBuffers      = &cmd;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores    = &m_renderFinishedSem[m_currentFrame];

        vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, m_inFlightFences[m_currentFrame]);

        VkPresentInfoKHR presentInfo{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores    = &m_renderFinishedSem[m_currentFrame];
        presentInfo.swapchainCount     = 1;
        presentInfo.pSwapchains        = &m_swapchain;
        presentInfo.pImageIndices      = &m_imageIndex;

        VkResult res = vkQueuePresentKHR(m_presentQueue, &presentInfo);
        if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR) {
            RecreateSwapchain();
        }

        m_currentFrame = (m_currentFrame + 1) % kMaxFramesInFlight;
    }

    void SetCamera(const float view[16], const float proj[16], const float pos[3]) override {
        (void)view; (void)proj; (void)pos;
    }

    void SubmitMap(const float* verts, uint32_t nv,
                   const uint32_t* indices, uint32_t ni,
                   const MapMaterialGroupPOD* groups, uint32_t ng) override {
        // Milestone 2: Upload world geometry & material groups to VkBuffer
        (void)verts; (void)nv; (void)indices; (void)ni; (void)groups; (void)ng;
    }

    void SubmitStaticModels(const StaticModelDrawItem* items, uint32_t count) override {
        (void)items; (void)count;
    }

    void SubmitGameSnapshot(const GameRenderSnapshotPOD* snap) override {
        (void)snap;
    }

    void SubmitImGui(void* imDrawData) override {
        (void)imDrawData;
    }

    void SpawnSpark(const float pos[3], int count) override {
        (void)pos; (void)count;
    }

    void UpdateParticles(float dt) override {
        (void)dt;
    }

    void ProcessImGuiEvent(void* nativeEvent) override {
        (void)nativeEvent;
    }

    void SetPlayerHealth(float health) override {
        (void)health;
    }

    void SubmitEntities(const GameRenderBoxPOD* boxes, uint32_t count) override {
        (void)boxes; (void)count;
    }

private:
    static constexpr size_t kMaxFramesInFlight = 2;

    bool CreateInstance() {
        uint32_t extCount = 0;
        if (!SDL_Vulkan_GetInstanceExtensions(m_window, &extCount, nullptr)) return false;
        std::vector<const char*> extensions(extCount);
        SDL_Vulkan_GetInstanceExtensions(m_window, &extCount, extensions.data());

        VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        appInfo.pApplicationName = "Retro Engine";
        appInfo.apiVersion = VK_API_VERSION_1_2;

        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &appInfo;
        ci.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        ci.ppEnabledExtensionNames = extensions.data();

#ifdef __APPLE__
        extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        ci.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        ci.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        ci.ppEnabledExtensionNames = extensions.data();
#endif

        return vkCreateInstance(&ci, nullptr, &m_instance) == VK_SUCCESS;
    }

    bool PickPhysicalDevice() {
        uint32_t count = 0;
        vkEnumeratePhysicalDevices(m_instance, &count, nullptr);
        if (count == 0) return false;
        std::vector<VkPhysicalDevice> devices(count);
        vkEnumeratePhysicalDevices(m_instance, &count, devices.data());

        for (auto dev : devices) {
            uint32_t qCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, nullptr);
            std::vector<VkQueueFamilyProperties> queues(qCount);
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, queues.data());

            int gfx = -1, present = -1;
            for (uint32_t i = 0; i < qCount; ++i) {
                if (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) gfx = static_cast<int>(i);
                VkBool32 sup = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, m_surface, &sup);
                if (sup) present = static_cast<int>(i);
                if (gfx >= 0 && present >= 0) break;
            }
            if (gfx >= 0 && present >= 0) {
                m_physicalDevice = dev;
                m_gfxFamily = static_cast<uint32_t>(gfx);
                m_presentFamily = static_cast<uint32_t>(present);
                return true;
            }
        }
        return false;
    }

    bool CreateLogicalDevice() {
        float prio = 1.0f;
        std::vector<VkDeviceQueueCreateInfo> qInfos;
        VkDeviceQueueCreateInfo q0{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q0.queueFamilyIndex = m_gfxFamily;
        q0.queueCount = 1;
        q0.pQueuePriorities = &prio;
        qInfos.push_back(q0);

        if (m_presentFamily != m_gfxFamily) {
            VkDeviceQueueCreateInfo q1{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
            q1.queueFamilyIndex = m_presentFamily;
            q1.queueCount = 1;
            q1.pQueuePriorities = &prio;
            qInfos.push_back(q1);
        }

        const char* devExts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.queueCreateInfoCount = static_cast<uint32_t>(qInfos.size());
        ci.pQueueCreateInfos = qInfos.data();
        ci.enabledExtensionCount = 1;
        ci.ppEnabledExtensionNames = devExts;

        if (vkCreateDevice(m_physicalDevice, &ci, nullptr, &m_device) != VK_SUCCESS) return false;
        vkGetDeviceQueue(m_device, m_gfxFamily, 0, &m_graphicsQueue);
        vkGetDeviceQueue(m_device, m_presentFamily, 0, &m_presentQueue);
        return true;
    }

    bool CreateSwapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physicalDevice, m_surface, &caps);

        uint32_t fmtCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(fmtCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, formats.data());

        VkSurfaceFormatKHR chosen = formats[0];
        for (const auto& f : formats) {
            if (f.format == VK_FORMAT_B8G8R8A8_SRGB && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosen = f;
                break;
            }
        }
        m_swapchainFormat = chosen.format;

        int w = 1280, h = 720;
        SDL_Vulkan_GetDrawableSize(m_window, &w, &h);
        m_swapchainExtent = {
            std::clamp(static_cast<uint32_t>(w), caps.minImageExtent.width, caps.maxImageExtent.width),
            std::clamp(static_cast<uint32_t>(h), caps.minImageExtent.height, caps.maxImageExtent.height)
        };

        uint32_t imgCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount) imgCount = caps.maxImageCount;

        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = m_surface;
        ci.minImageCount = imgCount;
        ci.imageFormat = chosen.format;
        ci.imageColorSpace = chosen.colorSpace;
        ci.imageExtent = m_swapchainExtent;
        ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

        uint32_t families[] = {m_gfxFamily, m_presentFamily};
        if (m_gfxFamily != m_presentFamily) {
            ci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            ci.queueFamilyIndexCount = 2;
            ci.pQueueFamilyIndices = families;
        } else {
            ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }

        ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        ci.clipped = VK_TRUE;

        if (vkCreateSwapchainKHR(m_device, &ci, nullptr, &m_swapchain) != VK_SUCCESS) return false;

        vkGetSwapchainImagesKHR(m_device, m_swapchain, &imgCount, nullptr);
        m_swapchainImages.resize(imgCount);
        vkGetSwapchainImagesKHR(m_device, m_swapchain, &imgCount, m_swapchainImages.data());

        m_swapchainImageViews.resize(imgCount);
        for (size_t i = 0; i < imgCount; ++i) {
            VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            iv.image = m_swapchainImages[i];
            iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
            iv.format = m_swapchainFormat;
            iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCreateImageView(m_device, &iv, nullptr, &m_swapchainImageViews[i]);
        }
        return true;
    }

    void CleanupSwapchain() {
        for (auto view : m_swapchainImageViews) {
            if (view) vkDestroyImageView(m_device, view, nullptr);
        }
        m_swapchainImageViews.clear();
        m_swapchainImages.clear();
        if (m_swapchain) {
            vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
            m_swapchain = VK_NULL_HANDLE;
        }
    }

    void RecreateSwapchain() {
        vkDeviceWaitIdle(m_device);
        CleanupSwapchain();
        CreateSwapchain();
    }

    bool CreateCommandPoolAndBuffers() {
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = m_gfxFamily;
        if (vkCreateCommandPool(m_device, &pci, nullptr, &m_cmdPool) != VK_SUCCESS) return false;

        m_cmdBuffers.resize(kMaxFramesInFlight);
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = m_cmdPool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = static_cast<uint32_t>(kMaxFramesInFlight);
        return vkAllocateCommandBuffers(m_device, &ai, m_cmdBuffers.data()) == VK_SUCCESS;
    }

    bool CreateSyncObjects() {
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        for (size_t i = 0; i < kMaxFramesInFlight; ++i) {
            if (vkCreateSemaphore(m_device, &si, nullptr, &m_imageAvailableSem[i]) != VK_SUCCESS ||
                vkCreateSemaphore(m_device, &si, nullptr, &m_renderFinishedSem[i]) != VK_SUCCESS ||
                vkCreateFence(m_device, &fi, nullptr, &m_inFlightFences[i]) != VK_SUCCESS) {
                return false;
            }
        }
        return true;
    }

    static void TransitionImage(VkCommandBuffer cmd, VkImage image,
                                VkImageLayout oldLayout, VkImageLayout newLayout,
                                VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                                VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        barrier.srcAccessMask = srcAccess;
        barrier.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    SDL_Window*  m_window = nullptr;
    std::string  m_gameRoot;
    IConsole*    m_console = nullptr;

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkSurfaceKHR     m_surface        = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    uint32_t         m_gfxFamily      = 0;
    uint32_t         m_presentFamily  = 0;
    VkQueue          m_graphicsQueue  = VK_NULL_HANDLE;
    VkQueue          m_presentQueue   = VK_NULL_HANDLE;

    VkSwapchainKHR             m_swapchain       = VK_NULL_HANDLE;
    VkFormat                   m_swapchainFormat = VK_FORMAT_B8G8R8A8_SRGB;
    VkExtent2D                 m_swapchainExtent{};
    std::vector<VkImage>       m_swapchainImages;
    std::vector<VkImageView>   m_swapchainImageViews;

    VkCommandPool                m_cmdPool = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> m_cmdBuffers;
    VkSemaphore                  m_imageAvailableSem[kMaxFramesInFlight]{};
    VkSemaphore                  m_renderFinishedSem[kMaxFramesInFlight]{};
    VkFence                      m_inFlightFences[kMaxFramesInFlight]{};
    size_t                       m_currentFrame = 0;
    uint32_t                     m_imageIndex   = 0;
    bool                         m_minimized    = false;
};

extern "C" RETRO_API IRenderer* CreateRenderer() { return new VkRendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer* p) { delete p; }
