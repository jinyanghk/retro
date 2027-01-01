// renderer_vk/VkRenderer.cpp
#include "IRenderer.h"
#include "IConsole.h"
#include "RetroAPI.h"
#include "VkTextureCache.h"
#include "VkModelCache.h"
#include "particle_vert_spv.h"
#include "particle_frag_spv.h"
#include "skybox_vert_spv.h"
#include "skybox_frag_spv.h"
#include "AnimationHelper.h"

#ifdef _MSC_VER
#include "SDL.h"
#include "SDL_vulkan.h"
#else
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#endif

#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_vulkan.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

#include "world_vert_spv.h"
#include "world_frag_spv.h"
#include "entity_vert_spv.h"
#include "entity_frag_spv.h"
#include "model_vert_spv.h"
#include "model_frag_spv.h"

namespace fs = std::filesystem;

static float main_scale = 1.0f;

static fs::path GetSelfModuleDir()
{
#ifdef _WIN32
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&GetSelfModuleDir), &hm))
    {
        char buf[MAX_PATH];
        DWORD len = GetModuleFileNameA(hm, buf, MAX_PATH);
        if (len > 0 && len < MAX_PATH)
            return fs::path(buf).parent_path();
    }
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0)
        return fs::weakly_canonical(fs::path(buf)).parent_path();
#else
    char buf[4096];
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0)
    {
        buf[len] = '\0';
        return fs::path(buf).parent_path();
    }
#endif
    return fs::current_path();
}

struct WorldPushConstants
{
    glm::mat4 mvp;
    int alphaTest;
};

struct EntityPushConstants
{
    glm::mat4 mvp;
    glm::vec4 color;
};

struct ModelPushConstants
{
    glm::mat4 mvp;
    glm::mat4 model;
    glm::vec4 tint;
    int hasTexture;
};

struct VkMapDrawGroup
{
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    VkDescriptorSet descSet = VK_NULL_HANDLE;
    int alphaTest = 0;
};

struct CachedStaticModel
{
    std::string modelPath;
    glm::mat4 modelMatrix{1.0f};
    glm::vec3 color{1.0f};
};

class VkRendererImpl : public IRenderer
{
public:
    bool Init(void *sdlWindow) override
    {
        m_window = static_cast<SDL_Window *>(sdlWindow);
        if (!m_window)
            return false;

        if (!CreateInstance())
            return false;
        if (!SDL_Vulkan_CreateSurface(m_window, m_instance, &m_surface))
        {
            std::cerr << "[VkRenderer] SDL_Vulkan_CreateSurface failed: " << SDL_GetError() << "\n";
            return false;
        }
        if (!PickPhysicalDevice())
            return false;
        if (!CreateLogicalDevice())
            return false;
        if (!CreateSwapchain())
            return false;
        if (!CreateDepthResources())
            return false;
        if (!CreateRenderPass())
            return false;
        if (!CreateFramebuffers())
            return false;
        if (!CreateCommandPoolAndBuffers())
            return false;
        if (!CreateDescriptorSetLayout())
            return false;

        if (!m_texCache.Init(m_physicalDevice, m_device, m_graphicsQueue, m_cmdPool, m_texSetLayout))
        {
            std::cerr << "[VkRenderer] VkTextureCache::Init failed.\n";
            return false;
        }
        m_texCache.SetGameRoot(m_gameRoot);

        m_modelCache.Init(m_physicalDevice, m_device, &m_texCache, m_bonesSetLayout);
        m_modelCache.SetGameRoot(m_gameRoot);

        if (!CreateUnitCubeMesh())
            return false;
        if (!CreateWorldPipeline())
            return false;
        if (!CreateEntityPipeline())
            return false;
        if (!CreateModelPipeline())
            return false;

        if (!CreateSkyboxPipeline()) return false;
        if (!CreateSkyboxVertexBuffer()) return false;

        if (!CreateParticlePipeline()) return false;
        if (!CreateParticleTexture()) return false;
        if (!CreateParticleDescriptorSet()) return false;

        if (!CreateSyncObjects())
            return false;
        if (!InitImGui())
            return false;

        std::cout << "[VkRenderer] Initialized (World + Models + Viewmodel + ImGui).\n";
        return true;
    }

    void Shutdown() override
    {
        if (m_device != VK_NULL_HANDLE)
        {
            vkDeviceWaitIdle(m_device);
        }

        ShutdownImGui();

        if (m_skyboxTex.view) vkDestroyImageView(m_device, m_skyboxTex.view, nullptr);
        if (m_skyboxTex.image) vkDestroyImage(m_device, m_skyboxTex.image, nullptr);
        if (m_skyboxTex.memory) vkFreeMemory(m_device, m_skyboxTex.memory, nullptr);
        DestroyBuffer(m_skyboxVB, m_skyboxVBMem);
        if (m_skyboxPipeline) vkDestroyPipeline(m_device, m_skyboxPipeline, nullptr);
        if (m_skyboxPipelineLayout) vkDestroyPipelineLayout(m_device, m_skyboxPipelineLayout, nullptr);

        m_modelCache.Shutdown();
        m_texCache.Shutdown();
        // 粒子
        DestroyBuffer(m_particleVB, m_particleVBMem);
        if (m_particlePipeline) vkDestroyPipeline(m_device, m_particlePipeline, nullptr);
        if (m_particleLayout) vkDestroyPipelineLayout(m_device, m_particleLayout, nullptr);
        if (m_particleTexView) vkDestroyImageView(m_device, m_particleTexView, nullptr);
        if (m_particleTex) vkDestroyImage(m_device, m_particleTex, nullptr);
        if (m_particleTexMem) vkFreeMemory(m_device, m_particleTexMem, nullptr);
        if (m_particleSampler) vkDestroySampler(m_device, m_particleSampler, nullptr);
        if (m_particlePool) vkDestroyDescriptorPool(m_device, m_particlePool, nullptr);
        
        m_drawGroups.clear();

        DestroyBuffer(m_mapVB, m_mapVBMem);
        DestroyBuffer(m_mapIB, m_mapIBMem);
        DestroyBuffer(m_cubeVB, m_cubeVBMem);
        DestroyBuffer(m_cubeIB, m_cubeIBMem);

        if (m_modelPipeline)
            vkDestroyPipeline(m_device, m_modelPipeline, nullptr);
        if (m_modelPipelineLayout)
            vkDestroyPipelineLayout(m_device, m_modelPipelineLayout, nullptr);
        if (m_entityPipeline)
            vkDestroyPipeline(m_device, m_entityPipeline, nullptr);
        if (m_entityPipelineLayout)
            vkDestroyPipelineLayout(m_device, m_entityPipelineLayout, nullptr);
        if (m_worldPipeline)
            vkDestroyPipeline(m_device, m_worldPipeline, nullptr);
        if (m_worldPipelineLayout)
            vkDestroyPipelineLayout(m_device, m_worldPipelineLayout, nullptr);
        if (m_texSetLayout)
            vkDestroyDescriptorSetLayout(m_device, m_texSetLayout, nullptr);

        for (size_t i = 0; i < kMaxFramesInFlight; ++i)
        {
            if (m_renderFinishedSem[i])
                vkDestroySemaphore(m_device, m_renderFinishedSem[i], nullptr);
            if (m_imageAvailableSem[i])
                vkDestroySemaphore(m_device, m_imageAvailableSem[i], nullptr);
            if (m_inFlightFences[i])
                vkDestroyFence(m_device, m_inFlightFences[i], nullptr);
        }
        if (m_cmdPool)
            vkDestroyCommandPool(m_device, m_cmdPool, nullptr);

        CleanupSwapchainAndDepth();
        if (m_renderPass)
            vkDestroyRenderPass(m_device, m_renderPass, nullptr);
        if (m_device)
            vkDestroyDevice(m_device, nullptr);
        if (m_surface)
            vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
        if (m_instance)
            vkDestroyInstance(m_instance, nullptr);

        m_device = VK_NULL_HANDLE;
        m_surface = VK_NULL_HANDLE;
        m_instance = VK_NULL_HANDLE;       
    }

    void SetGameRoot(const char *gameRoot) override
    {
        m_gameRoot = gameRoot ? gameRoot : "";
        m_texCache.SetGameRoot(m_gameRoot);
        m_modelCache.SetGameRoot(m_gameRoot);
    }

    void SetConsole(IConsole *console) override
    {
        m_console = console;
    }

    void SetSkybox(const char* skyName) override {
        if (!skyName || !skyName[0]) return;
        std::string name = skyName;
        if (m_skyName == name && m_skyboxTex.view != VK_NULL_HANDLE) return;
        m_skyName = name;
        const char* faces[6] = {"rt","lf","ft","bk","up","dn"};
        std::vector<std::string> paths;
        for (int i = 0; i < 6; ++i)
            paths.push_back(std::string("materials/skybox/") + name + faces[i] + ".png");
        m_skyboxTex = m_texCache.GetCubemap(paths);
        std::cout << "[VkSkybox] '" << name << "' view=" << (void*)m_skyboxTex.view << "\n";
    }
    
    void SetCamera(const float view[16], const float proj[16], const float pos[3]) override
    {
        if (view)
            m_view = glm::make_mat4(view);
        if (proj)
        {
            m_proj = glm::make_mat4(proj);
            m_proj[1][1] *= -1.0f; // Flip Y for Vulkan NDC
        }
        if (pos)
            m_camPos = glm::vec3(pos[0], pos[1], pos[2]);
    }

    void SubmitMap(const float *verts, uint32_t nv,
                   const uint32_t *indices, uint32_t ni,
                   const MapMaterialGroupPOD *groups, uint32_t ng) override
    {
        vkDeviceWaitIdle(m_device);
        DestroyBuffer(m_mapVB, m_mapVBMem);
        DestroyBuffer(m_mapIB, m_mapIBMem);
        m_drawGroups.clear();
        m_mapVertexCount = 0;
        m_mapIndexCount = 0;
        m_mapUploaded = false;

        if (!verts || nv == 0 || !indices || ni == 0)
            return;

        VkDeviceSize vbSize = static_cast<VkDeviceSize>(nv) * 11 * sizeof(float);
        VkDeviceSize ibSize = static_cast<VkDeviceSize>(ni) * sizeof(uint32_t);

        if (!CreateBuffer(vbSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_mapVB, m_mapVBMem))
            return;
        void *mapped = nullptr;
        vkMapMemory(m_device, m_mapVBMem, 0, vbSize, 0, &mapped);
        std::memcpy(mapped, verts, vbSize);
        vkUnmapMemory(m_device, m_mapVBMem);

        if (!CreateBuffer(ibSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_mapIB, m_mapIBMem))
        {
            DestroyBuffer(m_mapVB, m_mapVBMem);
            return;
        }
        vkMapMemory(m_device, m_mapIBMem, 0, ibSize, 0, &mapped);
        std::memcpy(mapped, indices, ibSize);
        vkUnmapMemory(m_device, m_mapIBMem);

        if (groups && ng > 0)
        {
            m_drawGroups.reserve(ng);
            for (uint32_t i = 0; i < ng; ++i)
            {
                const auto &g = groups[i];
                std::string matName = (g.name && g.name[0] != '\0') ? g.name : "default";

                VkMapDrawGroup dg{};
                dg.indexOffset = g.indexOffset;
                dg.indexCount = g.indexCount;
                dg.descSet = m_texCache.GetMaterialDescriptor(matName);

                std::string lowerMat = matName;
                std::transform(lowerMat.begin(), lowerMat.end(), lowerMat.begin(), ::tolower);
                if (lowerMat.find("foliage") != std::string::npos ||
                    lowerMat.find("grate") != std::string::npos ||
                    lowerMat.find("fence") != std::string::npos ||
                    lowerMat.find("vine") != std::string::npos ||
                    lowerMat.find("leaf") != std::string::npos ||
                    lowerMat.find("chainlink") != std::string::npos)
                {
                    dg.alphaTest = 1;
                }
                m_drawGroups.push_back(dg);
            }
        }
        else
        {
            VkMapDrawGroup dg{};
            dg.indexOffset = 0;
            dg.indexCount = ni;
            dg.descSet = m_texCache.GetMaterialDescriptor("default");
            m_drawGroups.push_back(dg);
        }

        m_mapVertexCount = nv;
        m_mapIndexCount = ni;
        m_mapUploaded = true;
        std::cout << "[VkRenderer] Uploaded map: " << nv << " verts, "
                  << ni << " indices, " << ng << " material groups.\n";
    }

    void SubmitEntities(const GameRenderBoxPOD *boxes, uint32_t count) override
    {
        m_frameBoxes.clear();
        if (boxes && count > 0)
        {
            m_frameBoxes.assign(boxes, boxes + count);
        }
    }

    void SubmitDebugLines(const DebugLine* lines, uint32_t count) override {
        m_debugLines.assign(lines, lines + count);
    }    

    void SubmitStaticModels(const StaticModelDrawItem *items, uint32_t count) override
    {
        m_frameModels.clear();
        if (!items || count == 0)
            return;
        m_frameModels.reserve(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            CachedStaticModel cm;
            cm.modelPath = items[i].modelPath ? items[i].modelPath : "";
            cm.modelMatrix = glm::make_mat4(items[i].model);
            cm.color = glm::vec3(1.0f);
            m_frameModels.push_back(std::move(cm));
        }
    }

    void SubmitGameSnapshot(const GameRenderSnapshotPOD *snap) override
    {
        if (snap)
        {
            m_snapshot = *snap;
            m_hasSnapshot = true;
        }
        else
        {
            m_hasSnapshot = false;
        }
    }

    void ProcessImGuiEvent(void *nativeEvent) override
    {
        if (m_imguiInitialized && nativeEvent)
        {
            ImGui_ImplSDL2_ProcessEvent(static_cast<const SDL_Event *>(nativeEvent));
        }
    }

    void SetPlayerHealth(float health) override
    {
        m_playerHealth = health;
    }

    void SubmitImGui(void *imDrawData) override
    {
        (void)imDrawData;
    }

    void SpawnSpark(const float pos[3], int count) override
    {
        (void)pos;
        (void)count;
    }

    void UpdateParticles(float dt) override {
        for (size_t i = 0; i < m_particles.size(); ) {
            VkParticle& p = m_particles[i];
            p.life -= dt;
            if (p.life <= 0.0f) { m_particles[i] = m_particles.back(); m_particles.pop_back(); continue; }
            p.vel *= (1.0f - p.drag * dt);
            p.vel.y += p.gravity * dt;
            p.pos += p.vel * dt;
            ++i;
        }
    }

    void SpawnParticleEffect(ParticleEffect type, const float pos[3],
                            const float dir[3], float scale, int count) override {
        glm::vec3 p(pos[0], pos[1], pos[2]);
        glm::vec3 d = dir ? glm::vec3(dir[0], dir[1], dir[2]) : glm::vec3(0, 1, 0);
        switch (type) {
            case ParticleEffect::Spark: SpawnSparkP(p, count); break;
            case ParticleEffect::Fire:  SpawnFireP(p, d, scale, count); break;
            case ParticleEffect::Steam: SpawnSteamP(p, d, scale, count); break;
        }
    }


    void BeginFrame(int width, int height) override
    {
        m_frameBoxes.clear();
        m_frameModels.clear();

        if (width <= 0 || height <= 0)
        {
            m_minimized = true;
            return;
        }
        m_minimized = false;

        vkWaitForFences(m_device, 1, &m_inFlightFences[m_currentFrame], VK_TRUE, UINT64_MAX);

        VkResult res = vkAcquireNextImageKHR(
            m_device, m_swapchain, UINT64_MAX,
            m_imageAvailableSem[m_currentFrame], VK_NULL_HANDLE, &m_imageIndex);

        if (res == VK_ERROR_OUT_OF_DATE_KHR)
        {
            RecreateSwapchain();
            m_minimized = true;
            return;
        }

        vkResetFences(m_device, 1, &m_inFlightFences[m_currentFrame]);

        if (m_imguiInitialized)
        {
            ImGui_ImplVulkan_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
        }
    }

    void EndFrame() override
    {
        if (m_minimized)
            return;

        ImDrawData *imguiDrawData = nullptr;
        if (m_imguiInitialized)
        {
            RenderImGuiHUDAndConsole();
            ImGui::Render();
            imguiDrawData = ImGui::GetDrawData();
        }

        VkCommandBuffer cmd = m_cmdBuffers[m_currentFrame];
        vkResetCommandBuffer(cmd, 0);

        VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(cmd, &beginInfo);

        VkClearValue clearValues[2]{};
        clearValues[0].color = {{0.45f, 0.62f, 0.82f, 1.0f}};
        clearValues[1].depthStencil = {1.0f, 0};

        VkRenderPassBeginInfo rpInfo{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rpInfo.renderPass = m_renderPass;
        rpInfo.framebuffer = m_framebuffers[m_imageIndex];
        rpInfo.renderArea.offset = {0, 0};
        rpInfo.renderArea.extent = m_swapchainExtent;
        rpInfo.clearValueCount = 2;
        rpInfo.pClearValues = clearValues;

        vkCmdBeginRenderPass(cmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = static_cast<float>(m_swapchainExtent.width);
        viewport.height = static_cast<float>(m_swapchainExtent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &viewport);

        VkRect2D scissor{{0, 0}, m_swapchainExtent};
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        glm::mat4 vp = m_proj * m_view;

        // 0. Skybox（depth LESS_OR_EQUAL, depth write off）
        if (m_skyboxTex.view != VK_NULL_HANDLE && m_skyboxPipeline != VK_NULL_HANDLE) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_skyboxPipeline);
            struct SkyPC { glm::mat4 view; glm::mat4 proj; };
            SkyPC spc{ m_view, m_proj };
            vkCmdPushConstants(cmd, m_skyboxPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(spc), &spc);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_skyboxPipelineLayout,
                                    0, 1, &m_skyboxTex.descriptorSet, 0, nullptr);
            VkDeviceSize off = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m_skyboxVB, &off);
            vkCmdDraw(cmd, 36, 1, 0, 0);
        }

        // 1. World Map Geometry
        if (m_mapUploaded && m_mapVB != VK_NULL_HANDLE && m_mapIB != VK_NULL_HANDLE)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_worldPipeline);

            VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m_mapVB, &offset);
            vkCmdBindIndexBuffer(cmd, m_mapIB, 0, VK_INDEX_TYPE_UINT32);

            WorldPushConstants pc{};
            pc.mvp = vp;

            for (const auto &dg : m_drawGroups)
            {
                if (dg.indexCount == 0 || dg.descSet == VK_NULL_HANDLE)
                    continue;
                pc.alphaTest = dg.alphaTest;
                vkCmdPushConstants(cmd, m_worldPipelineLayout,
                                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(WorldPushConstants), &pc);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                        m_worldPipelineLayout, 0, 1, &dg.descSet, 0, nullptr);
                vkCmdDrawIndexed(cmd, dg.indexCount, 1, dg.indexOffset, 0, 0);
            }
        }

        // 2. Entities (3D Model if box.modelName is set)
        for (const auto &box : m_frameBoxes)
        {
            const VkLoadedModel *entMdl = (box.modelName[0] != '\0')
                                              ? m_modelCache.GetModel(box.modelName)
                                              : nullptr;
            if (!entMdl)
                continue;

            // 和 GL 一致：entityType==3（丧尸）脚底 = center - halfExtents.y（去掉之前的 +36）
            glm::vec3 feetPos(box.center[0], box.center[1], box.center[2]);
            if (box.entityType == 3) feetPos.y -= box.halfExtents[1];

            glm::mat4 model = glm::translate(glm::mat4(1.0f), feetPos);
            model = glm::rotate(model, glm::radians(box.yaw), glm::vec3(0.0f, 1.0f, 0.0f));

            // 骨骼动画
            std::vector<glm::mat4> boneMatrices(100, glm::mat4(1.0f));
            if (entMdl->scene && !entMdl->anims.empty() &&
                (box.entityType == 3 || box.animName[0] != '\0'))
            {
                std::string targetAnim = box.animName;
                std::transform(targetAnim.begin(), targetAnim.end(), targetAnim.begin(), ::tolower);

                if (targetAnim.empty()) {
                    switch (box.animState) {
                        case 1: targetAnim = "walk";   break;
                        case 2: targetAnim = "attack"; break;
                        case 4: targetAnim = "ragdoll"; break;
                        default: targetAnim = "idle";  break;
                    }
                }

                int animIdx = -1;
                for (size_t a = 0; a < entMdl->anims.size(); ++a) {
                    std::string an = entMdl->anims[a].name;
                    std::transform(an.begin(), an.end(), an.begin(), ::tolower);
                    if (an.find(targetAnim) != std::string::npos) { animIdx = (int)a; break; }
                }
                if (animIdx < 0) {
                    for (size_t a = 0; a < entMdl->anims.size(); ++a) {
                        std::string an = entMdl->anims[a].name;
                        std::transform(an.begin(), an.end(), an.begin(), ::tolower);
                        if (an.find("idle") != std::string::npos) { animIdx = (int)a; break; }
                    }
                }
                if (animIdx < 0) animIdx = 0;

                const auto& anim = entMdl->anims[animIdx];
                float globalTime = (float)SDL_GetTicks() / 1000.0f;
                float animTime = fmod(globalTime, anim.duration > 0 ? anim.duration : 1.0f);
                AnimHelper::BuildSkinningMatrices(entMdl->scene->mRootNode, anim, animTime,
                                                  entMdl->boneMap, boneMatrices);
            }

            // 更新 uBones buffer
            if (entMdl->boneBuf && entMdl->boneBufMem)
            {
                void *mapped = nullptr;
                if (vkMapMemory(m_device, entMdl->boneBufMem, 0, sizeof(glm::mat4) * 100, 0, &mapped) == VK_SUCCESS)
                {
                    memcpy(mapped, boneMatrices.data(), sizeof(glm::mat4) * 100);
                    vkUnmapMemory(m_device, entMdl->boneBufMem);
                }
            }

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_modelPipeline);

            ModelPushConstants mpc{};
            mpc.mvp = vp * model;
            mpc.model = model;
            bool hasColor = (box.color[0] > 0.0f || box.color[1] > 0.0f || box.color[2] > 0.0f);
            mpc.tint = hasColor
                           ? glm::vec4(box.color[0], box.color[1], box.color[2], 1.0f)
                           : glm::vec4(1.0f);

            for (const auto &sm : entMdl->meshes)
            {
                mpc.hasTexture = sm.hasTexture ? 1 : 0;
                vkCmdPushConstants(cmd, m_modelPipelineLayout,
                                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(ModelPushConstants), &mpc);

                // 绑 2 个 set：0=texture，1=bones
                VkDescriptorSet sets[2] = { sm.texDescSet, entMdl->boneDescSet };
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                        m_modelPipelineLayout, 0, 2, sets, 0, nullptr);

                VkDeviceSize offset = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &sm.vb, &offset);
                vkCmdBindIndexBuffer(cmd, sm.ib, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, sm.indexCount, 1, 0, 0, 0);
            }
        }

        // 3. Static Assimp Models (SubmitStaticModels)
        if (!m_frameModels.empty())
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_modelPipeline);

            for (const auto &item : m_frameModels)
            {
                const VkLoadedModel *mdl = m_modelCache.GetModel(item.modelPath);
                if (!mdl)
                    continue;

                ModelPushConstants mpc{};
                mpc.mvp = vp * item.modelMatrix;
                mpc.model = item.modelMatrix;
                mpc.tint = glm::vec4(item.color, 1.0f);

                for (const auto &sm : mdl->meshes)
                {
                    mpc.hasTexture = sm.hasTexture ? 1 : 0;
                    vkCmdPushConstants(cmd, m_modelPipelineLayout,
                                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0, sizeof(ModelPushConstants), &mpc);
                    VkDescriptorSet sets[2] = { sm.texDescSet, mdl->boneDescSet };
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                            m_modelPipelineLayout, 0, 2, sets, 0, nullptr);
                    VkDeviceSize offset = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &sm.vb, &offset);
                    vkCmdBindIndexBuffer(cmd, sm.ib, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, sm.indexCount, 1, 0, 0, 0);
                }
            }
        }

        // 3.5 粒子
        RenderParticles(cmd);

        // 4. First-Person Weapon Viewmodel (View-Space with 0.05f scale, matching renderer_gl)
        if (m_hasSnapshot && m_snapshot.weaponModelPath[0] != '\0') {
            const VkLoadedModel *vm = m_modelCache.GetModel(m_snapshot.weaponModelPath);
            if (vm) {
                // 清 depth（保留）
                VkClearAttachment clearDepth{};
                clearDepth.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                clearDepth.clearValue.depthStencil = {1.0f, 0};
                VkClearRect clearRect{};
                clearRect.rect.offset = {0, 0};
                clearRect.rect.extent = m_swapchainExtent;
                clearRect.baseArrayLayer = 0;
                clearRect.layerCount = 1;
                vkCmdClearAttachments(cmd, 1, &clearDepth, 1, &clearRect);

                // 武器骨骼动画
                std::vector<glm::mat4> gunBones(100, glm::mat4(1.0f));
                if (vm->scene && !vm->anims.empty()) {
                    std::string targetAnim = "idle";
                    if (m_snapshot.weaponAnimState == 1) targetAnim = "fire";
                    if (m_snapshot.weaponAnimState == 2) targetAnim = "reload";
                    int animIdx = -1;
                    for (size_t a = 0; a < vm->anims.size(); ++a) {
                        std::string n = vm->anims[a].name;
                        std::transform(n.begin(), n.end(), n.begin(), ::tolower);
                        if (n.find(targetAnim) != std::string::npos) { animIdx = (int)a; break; }
                    }
                    if (animIdx < 0) animIdx = 0;
                    const auto& anim = vm->anims[animIdx];
                    float globalTime = (float)SDL_GetTicks() / 1000.0f;
                    float animTime = fmod(globalTime, anim.duration > 0 ? anim.duration : 1.0f);
                    AnimHelper::BuildSkinningMatrices(vm->scene->mRootNode, anim, animTime,
                                                    vm->boneMap, gunBones);
                }
                if (vm->boneBuf && vm->boneBufMem) {
                    void* mapped = nullptr;
                    if (vkMapMemory(m_device, vm->boneBufMem, 0, sizeof(glm::mat4)*100, 0, &mapped) == VK_SUCCESS) {
                        memcpy(mapped, gunBones.data(), sizeof(glm::mat4)*100);
                        vkUnmapMemory(m_device, vm->boneBufMem);
                    }
                }

                float recoilKick = 0.0f, recoilPitch = 0.0f;
                if (m_snapshot.recoilDuration > 0.0f && m_snapshot.recoilTimer > 0.0f) {
                    float t = m_snapshot.recoilTimer / m_snapshot.recoilDuration;
                    recoilKick = t * 2.5f;
                    recoilPitch = t * 8.0f;
                }

                glm::mat4 gunModel(1.0f);
                gunModel = glm::translate(gunModel, glm::vec3(
                    m_snapshot.weaponOffset[0], m_snapshot.weaponOffset[1],
                    m_snapshot.weaponOffset[2] + recoilKick));
                gunModel = glm::rotate(gunModel, glm::radians(m_snapshot.weaponRotation[0] + recoilPitch), glm::vec3(1,0,0));
                gunModel = glm::rotate(gunModel, glm::radians(m_snapshot.weaponRotation[1]), glm::vec3(0,1,0));
                gunModel = glm::rotate(gunModel, glm::radians(m_snapshot.weaponRotation[2]), glm::vec3(0,0,1));
                gunModel = glm::scale(gunModel, glm::vec3(
                    m_snapshot.weaponScale[0], m_snapshot.weaponScale[1], m_snapshot.weaponScale[2])); // 去掉 *0.05f

                // 武器近裁剪 proj（near 0.01），并应用 Vulkan Y flip
                float aspect = (float)m_swapchainExtent.width / (float)m_swapchainExtent.height;
                glm::mat4 gunProj = glm::perspective(glm::radians(60.0f), aspect, 0.01f, 100.0f);
                gunProj[1][1] *= -1.0f;

                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_modelPipeline);

                ModelPushConstants mpc{};
                mpc.mvp = gunProj * gunModel; // view space
                mpc.model = gunModel;
                mpc.tint = glm::vec4(1.0f);

                for (const auto &sm : vm->meshes) {
                    mpc.hasTexture = sm.hasTexture ? 1 : 0;
                    vkCmdPushConstants(cmd, m_modelPipelineLayout,
                                    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                    0, sizeof(ModelPushConstants), &mpc);
                    // 关键：绑 2 个 set（0=tex, 1=bones）
                    VkDescriptorSet sets[2] = { sm.texDescSet, vm->boneDescSet };
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                            m_modelPipelineLayout, 0, 2, sets, 0, nullptr);
                    VkDeviceSize offset = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &sm.vb, &offset);
                    vkCmdBindIndexBuffer(cmd, sm.ib, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, sm.indexCount, 1, 0, 0, 0);
                }
            }
        }

        // 5. Dear ImGui Overlay (HUD, Crosshair, Debug Window, Console)
        if (m_imguiInitialized && imguiDrawData)
        {
            ImGui_ImplVulkan_RenderDrawData(imguiDrawData, cmd);
        }

        vkCmdEndRenderPass(cmd);
        vkEndCommandBuffer(cmd);

        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &m_imageAvailableSem[m_currentFrame];
        submitInfo.pWaitDstStageMask = &waitStage;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &m_renderFinishedSem[m_currentFrame];

        vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, m_inFlightFences[m_currentFrame]);

        VkPresentInfoKHR presentInfo{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &m_renderFinishedSem[m_currentFrame];
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &m_swapchain;
        presentInfo.pImageIndices = &m_imageIndex;

        VkResult res = vkQueuePresentKHR(m_presentQueue, &presentInfo);
        if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR)
        {
            RecreateSwapchain();
        }

        m_currentFrame = (m_currentFrame + 1) % kMaxFramesInFlight;
    }

    void SubmitDynamicLights(const DynamicLightPOD* lights, uint32_t count) override {

    }

    void SetGlobalLight(const float sunDir[3], const float sunColor[3], const float ambient[3]) override {
    }

private:
    static constexpr size_t kMaxFramesInFlight = 2;

    bool InitImGui()
    {
        VkDescriptorPoolSize poolSizes[] = {
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64}};
        VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        poolInfo.maxSets = 64;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = poolSizes;
        if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_imguiPool) != VK_SUCCESS)
        {
            return false;
        }

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGui::StyleColorsDark();

        // 根据显示器设置 DPI 缩放
        main_scale = ImGui_ImplSDL2_GetContentScaleForDisplay(0);
        ImGuiStyle& style = ImGui::GetStyle();
        style.ScaleAllSizes(main_scale);
        style.FontScaleDpi = main_scale;

        ImGui_ImplSDL2_InitForVulkan(m_window);

        ImGui_ImplVulkan_InitInfo initInfo{};
        initInfo.Instance                     = m_instance;
        initInfo.PhysicalDevice               = m_physicalDevice;
        initInfo.Device                       = m_device;
        initInfo.QueueFamily                  = m_gfxFamily;
        initInfo.Queue                        = m_graphicsQueue;
        initInfo.DescriptorPool               = m_imguiPool;
        initInfo.MinImageCount                = static_cast<uint32_t>(m_swapchainImages.size());
        initInfo.ImageCount                   = static_cast<uint32_t>(m_swapchainImages.size());
        initInfo.PipelineInfoMain.RenderPass  = m_renderPass;
        initInfo.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

        if (!ImGui_ImplVulkan_Init(&initInfo)) {
            return false;
        }

        m_imguiInitialized = true;
        return true;
    }

    void ShutdownImGui()
    {
        if (!m_imguiInitialized)
            return;
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        if (m_imguiPool != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorPool(m_device, m_imguiPool, nullptr);
            m_imguiPool = VK_NULL_HANDLE;
        }
        m_imguiInitialized = false;
    }

    void RenderImGuiHUDAndConsole()
    {
        ImGuiIO &io = ImGui::GetIO();

        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(240, 95), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Debug Window (Vulkan)"))
        {
            ImGui::Text("FPS: %.1f", io.Framerate);
            ImGui::Text("Camera Pos: %.1f, %.1f, %.1f", m_camPos.x, m_camPos.y, m_camPos.z);
        }
        ImGui::End();

        ImDrawList *fg = ImGui::GetForegroundDrawList();
        float cx = io.DisplaySize.x * 0.5f;
        float cy = io.DisplaySize.y * 0.5f;
        ImU32 crossCol = (m_hasSnapshot && m_snapshot.crosshairHitTimer > 0.0f)
                             ? IM_COL32(255, 60, 60, 230)
                             : IM_COL32(80, 255, 80, 220);
        fg->AddLine(ImVec2(cx - 8, cy), ImVec2(cx + 8, cy), crossCol, 1.5f);
        fg->AddLine(ImVec2(cx, cy - 8), ImVec2(cx, cy + 8), crossCol, 1.5f);

        char hpBuf[32];
        std::snprintf(hpBuf, sizeof(hpBuf), "HP: %.0f", m_playerHealth);
        fg->AddText(ImVec2(24.0f, io.DisplaySize.y - 44.0f), IM_COL32(230, 60, 60, 255), hpBuf);

        if (m_console && m_console->IsVisible()) {
            ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.8f, io.DisplaySize.y * 0.4f), ImGuiCond_FirstUseEver);
            ImGui::Begin("Console");
            int count = m_console->GetLogCount();
            for (int i = 0; i < count; ++i) {
                ImGui::TextUnformatted(m_console->GetLogLine(i));
            }
            ImGui::Separator();
            ImGui::Text("> %s", m_console->GetInputBuffer());
            ImGui::End();
        }

    }

    uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props)
    {
        VkPhysicalDeviceMemoryProperties memProps{};
        vkGetPhysicalDeviceMemoryProperties(m_physicalDevice, &memProps);
        for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i)
        {
            if ((typeFilter & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & props) == props)
            {
                return i;
            }
        }
        return UINT32_MAX;
    }

    bool CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                      VkMemoryPropertyFlags props, VkBuffer &buf, VkDeviceMemory &mem)
    {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = size;
        bi.usage = usage;
        bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer(m_device, &bi, nullptr, &buf) != VK_SUCCESS)
            return false;

        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(m_device, buf, &req);

        uint32_t memType = FindMemoryType(req.memoryTypeBits, props);
        if (memType == UINT32_MAX)
            return false;

        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memType;
        if (vkAllocateMemory(m_device, &ai, nullptr, &mem) != VK_SUCCESS)
            return false;

        vkBindBufferMemory(m_device, buf, mem, 0);
        return true;
    }

    void DestroyBuffer(VkBuffer &buf, VkDeviceMemory &mem)
    {
        if (buf != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(m_device, buf, nullptr);
            buf = VK_NULL_HANDLE;
        }
        if (mem != VK_NULL_HANDLE)
        {
            vkFreeMemory(m_device, mem, nullptr);
            mem = VK_NULL_HANDLE;
        }
    }

    bool CreateUnitCubeMesh()
    {
        const float v[] = {
            -0.5f,-0.5f, 0.5f,  0,0, 1,   0.5f,-0.5f, 0.5f,  0,0, 1,
             0.5f, 0.5f, 0.5f,  0,0, 1,  -0.5f, 0.5f, 0.5f,  0,0, 1,
             0.5f,-0.5f,-0.5f,  0,0,-1,  -0.5f,-0.5f,-0.5f,  0,0,-1,
            -0.5f, 0.5f,-0.5f,  0,0,-1,   0.5f, 0.5f,-0.5f,  0,0,-1,
             0.5f,-0.5f, 0.5f,  1,0, 0,   0.5f,-0.5f,-0.5f,  1,0, 0,
             0.5f, 0.5f,-0.5f,  1,0, 0,   0.5f, 0.5f, 0.5f,  1,0, 0,
            -0.5f,-0.5f,-0.5f, -1,0, 0,  -0.5f,-0.5f, 0.5f, -1,0, 0,
            -0.5f, 0.5f, 0.5f, -1,0, 0,  -0.5f, 0.5f,-0.5f, -1,0, 0,
            -0.5f, 0.5f, 0.5f,  0,1, 0,   0.5f, 0.5f, 0.5f,  0,1, 0,
             0.5f, 0.5f,-0.5f,  0,1, 0,  -0.5f, 0.5f,-0.5f,  0,1, 0,
            -0.5f,-0.5f,-0.5f,  0,-1,0,   0.5f,-0.5f,-0.5f,  0,-1,0,
             0.5f,-0.5f, 0.5f,  0,-1,0,  -0.5f,-0.5f, 0.5f,  0,-1,0,
        };

        const uint32_t idx[] = {
            0, 1, 2, 2, 3, 0,
            4, 5, 6, 6, 7, 4,
            8, 9, 10, 10, 11, 8,
            12, 13, 14, 14, 15, 12,
            16, 17, 18, 18, 19, 16,
            20, 21, 22, 22, 23, 20};

        if (!CreateBuffer(sizeof(v), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_cubeVB, m_cubeVBMem))
            return false;
        void *mapped = nullptr;
        vkMapMemory(m_device, m_cubeVBMem, 0, sizeof(v), 0, &mapped);
        std::memcpy(mapped, v, sizeof(v));
        vkUnmapMemory(m_device, m_cubeVBMem);

        if (!CreateBuffer(sizeof(idx), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_cubeIB, m_cubeIBMem))
            return false;
        vkMapMemory(m_device, m_cubeIBMem, 0, sizeof(idx), 0, &mapped);
        std::memcpy(mapped, idx, sizeof(idx));
        vkUnmapMemory(m_device, m_cubeIBMem);
        return true;
    }

    VkShaderModule LoadShaderModule(const fs::path &spvPath)
    {
        std::ifstream f(spvPath, std::ios::binary | std::ios::ate);
        if (!f.is_open())
        {
            std::cerr << "[VkRenderer] Cannot open shader: " << spvPath << "\n";
            return VK_NULL_HANDLE;
        }
        size_t size = static_cast<size_t>(f.tellg());
        std::vector<uint32_t> code(size / sizeof(uint32_t));
        f.seekg(0);
        f.read(reinterpret_cast<char *>(code.data()), size);

        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = size;
        ci.pCode = code.data();

        VkShaderModule mod = VK_NULL_HANDLE;
        if (vkCreateShaderModule(m_device, &ci, nullptr, &mod) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        return mod;
    }

    VkShaderModule CreateShaderModuleFromMemory(const uint32_t *code, size_t codeSize)
    {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = codeSize;
        ci.pCode = code;

        VkShaderModule mod = VK_NULL_HANDLE;
        if (vkCreateShaderModule(m_device, &ci, nullptr, &mod) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        return mod;
    }

    bool BuildGraphicsPipeline(const uint32_t *vertCode, size_t vertSize,
                               const uint32_t *fragCode, size_t fragSize,
                               const VkVertexInputBindingDescription &binding,
                               const VkVertexInputAttributeDescription *attrs, uint32_t attrCount,
                               const VkDescriptorSetLayout *setLayouts, uint32_t setLayoutCount,
                               uint32_t pushConstantSize, VkCullModeFlags cullMode,
                               VkPipelineLayout &outLayout, VkPipeline &outPipeline)
    {
        VkShaderModule vertMod = CreateShaderModuleFromMemory(vertCode, vertSize);
        VkShaderModule fragMod = CreateShaderModuleFromMemory(fragCode, fragSize);
        if (!vertMod || !fragMod)
        {
            if (vertMod)
                vkDestroyShaderModule(m_device, vertMod, nullptr);
            if (fragMod)
                vkDestroyShaderModule(m_device, fragMod, nullptr);
            return false;
        }

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertMod, "main", nullptr};
        stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragMod, "main", nullptr};

        VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vertexInput.vertexBindingDescriptionCount = 1;
        vertexInput.pVertexBindingDescriptions = &binding;
        vertexInput.vertexAttributeDescriptionCount = attrCount;
        vertexInput.pVertexAttributeDescriptions = attrs;

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewportState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        VkDynamicState dynStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynState{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynState.dynamicStateCount = 2;
        dynState.pDynamicStates = dynStates;

        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = cullMode;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo depthStencil{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depthStencil.depthTestEnable = VK_TRUE;
        depthStencil.depthWriteEnable = VK_TRUE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;

        VkPipelineColorBlendAttachmentState blendAtt{};
        blendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                  VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        VkPipelineColorBlendStateCreateInfo colorBlend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colorBlend.attachmentCount = 1;
        colorBlend.pAttachments = &blendAtt;

        VkPushConstantRange pcRange{};
        pcRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pcRange.offset = 0;
        pcRange.size = pushConstantSize;

        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.setLayoutCount = setLayoutCount;
        layoutInfo.pSetLayouts = setLayouts;
        layoutInfo.pushConstantRangeCount = pushConstantSize > 0 ? 1u : 0u;
        layoutInfo.pPushConstantRanges = pushConstantSize > 0 ? &pcRange : nullptr;

        if (vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &outLayout) != VK_SUCCESS)
        {
            vkDestroyShaderModule(m_device, vertMod, nullptr);
            vkDestroyShaderModule(m_device, fragMod, nullptr);
            return false;
        }

        VkGraphicsPipelineCreateInfo pipeInfo{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pipeInfo.stageCount = 2;
        pipeInfo.pStages = stages;
        pipeInfo.pVertexInputState = &vertexInput;
        pipeInfo.pInputAssemblyState = &inputAssembly;
        pipeInfo.pViewportState = &viewportState;
        pipeInfo.pRasterizationState = &raster;
        pipeInfo.pMultisampleState = &msaa;
        pipeInfo.pDepthStencilState = &depthStencil;
        pipeInfo.pColorBlendState = &colorBlend;
        pipeInfo.pDynamicState = &dynState;
        pipeInfo.layout = outLayout;
        pipeInfo.renderPass = m_renderPass;
        pipeInfo.subpass = 0;

        VkResult res = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipeInfo, nullptr, &outPipeline);
        vkDestroyShaderModule(m_device, vertMod, nullptr);
        vkDestroyShaderModule(m_device, fragMod, nullptr);
        return res == VK_SUCCESS;
    }

    bool CreateWorldPipeline()
    {
        VkVertexInputBindingDescription binding{0, 11 * sizeof(float), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[4]{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 3 * sizeof(float)},
            {2, 0, VK_FORMAT_R32G32B32_SFLOAT, 6 * sizeof(float)},
            {3, 0, VK_FORMAT_R32G32B32_SFLOAT, 9 * sizeof(float)}};
        return BuildGraphicsPipeline(
            kWorldVertSpv, kWorldVertSpv_size,
            kWorldFragSpv, kWorldFragSpv_size,
            binding, attrs, 4, &m_texSetLayout, 1,
            sizeof(WorldPushConstants), VK_CULL_MODE_BACK_BIT,
            m_worldPipelineLayout, m_worldPipeline);
    }

    bool CreateEntityPipeline()
    {
        VkVertexInputBindingDescription binding{0, 6 * sizeof(float), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[2]{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 3 * sizeof(float)}};
        return BuildGraphicsPipeline(
            kEntityVertSpv, kEntityVertSpv_size,
            kEntityFragSpv, kEntityFragSpv_size,
            binding, attrs, 2, nullptr, 0,
            sizeof(EntityPushConstants), VK_CULL_MODE_BACK_BIT,
            m_entityPipelineLayout, m_entityPipeline);
    }

    bool CreateModelPipeline()
    {
        VkVertexInputBindingDescription binding{0, 64, VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[5]{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
            {2, 0, VK_FORMAT_R32G32B32_SFLOAT, 24},
            {3, 0, VK_FORMAT_R32G32B32A32_SINT, 32},
            {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48}};
        VkDescriptorSetLayout setLayouts[2] = { m_texSetLayout, m_bonesSetLayout };
        return BuildGraphicsPipeline(
            kModelVertSpv, kModelVertSpv_size,
            kModelFragSpv, kModelFragSpv_size,
            binding, attrs, 5, setLayouts, 2,
            sizeof(ModelPushConstants), VK_CULL_MODE_NONE,
            m_modelPipelineLayout, m_modelPipeline);
    }

    bool CreateInstance()
    {
        uint32_t extCount = 0;
        if (!SDL_Vulkan_GetInstanceExtensions(m_window, &extCount, nullptr))
            return false;
        std::vector<const char *> extensions(extCount);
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

    bool PickPhysicalDevice()
    {
        uint32_t count = 0;
        vkEnumeratePhysicalDevices(m_instance, &count, nullptr);
        if (count == 0)
            return false;
        std::vector<VkPhysicalDevice> devices(count);
        vkEnumeratePhysicalDevices(m_instance, &count, devices.data());

        for (auto dev : devices)
        {
            uint32_t qCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, nullptr);
            std::vector<VkQueueFamilyProperties> queues(qCount);
            vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, queues.data());

            int gfx = -1, present = -1;
            for (uint32_t i = 0; i < qCount; ++i)
            {
                if (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
                    gfx = static_cast<int>(i);
                VkBool32 sup = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, m_surface, &sup);
                if (sup)
                    present = static_cast<int>(i);
                if (gfx >= 0 && present >= 0)
                    break;
            }
            if (gfx >= 0 && present >= 0)
            {
                m_physicalDevice = dev;
                m_gfxFamily = static_cast<uint32_t>(gfx);
                m_presentFamily = static_cast<uint32_t>(present);
                return true;
            }
        }
        return false;
    }

    bool CreateLogicalDevice()
    {
        float prio = 1.0f;
        std::vector<VkDeviceQueueCreateInfo> qInfos;
        VkDeviceQueueCreateInfo q0{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q0.queueFamilyIndex = m_gfxFamily;
        q0.queueCount = 1;
        q0.pQueuePriorities = &prio;
        qInfos.push_back(q0);

        if (m_presentFamily != m_gfxFamily)
        {
            VkDeviceQueueCreateInfo q1{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
            q1.queueFamilyIndex = m_presentFamily;
            q1.queueCount = 1;
            q1.pQueuePriorities = &prio;
            qInfos.push_back(q1);
        }

        const char *devExts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.queueCreateInfoCount = static_cast<uint32_t>(qInfos.size());
        ci.pQueueCreateInfos = qInfos.data();
        ci.enabledExtensionCount = 1;
        ci.ppEnabledExtensionNames = devExts;

        if (vkCreateDevice(m_physicalDevice, &ci, nullptr, &m_device) != VK_SUCCESS)
            return false;
        vkGetDeviceQueue(m_device, m_gfxFamily, 0, &m_graphicsQueue);
        vkGetDeviceQueue(m_device, m_presentFamily, 0, &m_presentQueue);
        return true;
    }

    bool CreateSwapchain()
    {
        VkSurfaceCapabilitiesKHR caps{};
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physicalDevice, m_surface, &caps);

        uint32_t fmtCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(fmtCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, formats.data());

        VkSurfaceFormatKHR chosen = formats[0];
        for (const auto &f : formats)
        {
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            {
                chosen = f;
                break;
            }
        }
        m_swapchainFormat = chosen.format;

        int w = 1280, h = 720;
        SDL_Vulkan_GetDrawableSize(m_window, &w, &h);
        m_swapchainExtent = {
            std::clamp(static_cast<uint32_t>(w), caps.minImageExtent.width, caps.maxImageExtent.width),
            std::clamp(static_cast<uint32_t>(h), caps.minImageExtent.height, caps.maxImageExtent.height)};

        uint32_t imgCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount)
            imgCount = caps.maxImageCount;

        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = m_surface;
        ci.minImageCount = imgCount;
        ci.imageFormat = chosen.format;
        ci.imageColorSpace = chosen.colorSpace;
        ci.imageExtent = m_swapchainExtent;
        ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

        uint32_t families[] = {m_gfxFamily, m_presentFamily};
        if (m_gfxFamily != m_presentFamily)
        {
            ci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            ci.queueFamilyIndexCount = 2;
            ci.pQueueFamilyIndices = families;
        }
        else
        {
            ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }

        ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        ci.clipped = VK_TRUE;

        if (vkCreateSwapchainKHR(m_device, &ci, nullptr, &m_swapchain) != VK_SUCCESS)
            return false;

        vkGetSwapchainImagesKHR(m_device, m_swapchain, &imgCount, nullptr);
        m_swapchainImages.resize(imgCount);
        vkGetSwapchainImagesKHR(m_device, m_swapchain, &imgCount, m_swapchainImages.data());

        m_swapchainImageViews.resize(imgCount);
        for (size_t i = 0; i < imgCount; ++i)
        {
            VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            iv.image = m_swapchainImages[i];
            iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
            iv.format = m_swapchainFormat;
            iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCreateImageView(m_device, &iv, nullptr, &m_swapchainImageViews[i]);
        }
        return true;
    }

    bool CreateDepthResources()
    {
        m_depthFormat = VK_FORMAT_D32_SFLOAT;

        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = m_depthFormat;
        ii.extent = {m_swapchainExtent.width, m_swapchainExtent.height, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        if (vkCreateImage(m_device, &ii, nullptr, &m_depthImage) != VK_SUCCESS)
            return false;

        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(m_device, m_depthImage, &req);

        uint32_t memType = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (memType == UINT32_MAX)
            return false;

        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memType;
        if (vkAllocateMemory(m_device, &ai, nullptr, &m_depthMemory) != VK_SUCCESS)
            return false;
        vkBindImageMemory(m_device, m_depthImage, m_depthMemory, 0);

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = m_depthImage;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = m_depthFormat;
        vi.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        return vkCreateImageView(m_device, &vi, nullptr, &m_depthImageView) == VK_SUCCESS;
    }

    bool CreateRenderPass()
    {
        VkAttachmentDescription attachments[2]{};
        attachments[0].format = m_swapchainFormat;
        attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        attachments[1].format = m_depthFormat;
        attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;
        subpass.pDepthStencilAttachment = &depthRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ci.attachmentCount = 2;
        ci.pAttachments = attachments;
        ci.subpassCount = 1;
        ci.pSubpasses = &subpass;
        ci.dependencyCount = 1;
        ci.pDependencies = &dep;

        return vkCreateRenderPass(m_device, &ci, nullptr, &m_renderPass) == VK_SUCCESS;
    }

    bool CreateFramebuffers()
    {
        m_framebuffers.resize(m_swapchainImageViews.size());
        for (size_t i = 0; i < m_swapchainImageViews.size(); ++i)
        {
            VkImageView views[2] = {m_swapchainImageViews[i], m_depthImageView};
            VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            ci.renderPass = m_renderPass;
            ci.attachmentCount = 2;
            ci.pAttachments = views;
            ci.width = m_swapchainExtent.width;
            ci.height = m_swapchainExtent.height;
            ci.layers = 1;
            if (vkCreateFramebuffer(m_device, &ci, nullptr, &m_framebuffers[i]) != VK_SUCCESS)
            {
                return false;
            }
        }
        return true;
    }

    VkDescriptorSetLayout m_bonesSetLayout = VK_NULL_HANDLE;

    bool CreateDescriptorSetLayout() {
        VkDescriptorSetLayoutBinding samplerBinding{};
        samplerBinding.binding = 0;
        samplerBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        samplerBinding.descriptorCount = 1;
        samplerBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount = 1;
        ci.pBindings = &samplerBinding;
        if (vkCreateDescriptorSetLayout(m_device, &ci, nullptr, &m_texSetLayout) != VK_SUCCESS)
            return false;

        // bones 用 STORAGE_BUFFER（set 1 binding 0）
        VkDescriptorSetLayoutBinding bonesBinding{};
        bonesBinding.binding = 0;
        bonesBinding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bonesBinding.descriptorCount = 1;
        bonesBinding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

        VkDescriptorSetLayoutCreateInfo bci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        bci.bindingCount = 1;
        bci.pBindings = &bonesBinding;
        return vkCreateDescriptorSetLayout(m_device, &bci, nullptr, &m_bonesSetLayout) == VK_SUCCESS;
    }

    void CleanupSwapchainAndDepth()
    {
        for (auto fb : m_framebuffers)
        {
            if (fb)
                vkDestroyFramebuffer(m_device, fb, nullptr);
        }

        m_framebuffers.clear();
        if (m_depthImageView)
        {
            vkDestroyImageView(m_device, m_depthImageView, nullptr);
            m_depthImageView = VK_NULL_HANDLE;
        }
        if (m_depthImage)
        {
            vkDestroyImage(m_device, m_depthImage, nullptr);
            m_depthImage = VK_NULL_HANDLE;
        }
        if (m_depthMemory)
        {
            vkFreeMemory(m_device, m_depthMemory, nullptr);
            m_depthMemory = VK_NULL_HANDLE;
        }

        for (auto view : m_swapchainImageViews)
        {
            if (view)
                vkDestroyImageView(m_device, view, nullptr);
        }
        m_swapchainImageViews.clear();
        m_swapchainImages.clear();

        if (m_swapchain)
        {
            vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
            m_swapchain = VK_NULL_HANDLE;
        }
    }
    void RecreateSwapchain()
    {
        vkDeviceWaitIdle(m_device);
        CleanupSwapchainAndDepth();
        CreateSwapchain();
        CreateDepthResources();
        CreateFramebuffers();
    }
    bool CreateCommandPoolAndBuffers()
    {
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = m_gfxFamily;
        if (vkCreateCommandPool(m_device, &pci, nullptr, &m_cmdPool) != VK_SUCCESS)
            return false;
        m_cmdBuffers.resize(kMaxFramesInFlight);
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = m_cmdPool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = static_cast<uint32_t>(kMaxFramesInFlight);
        return vkAllocateCommandBuffers(m_device, &ai, m_cmdBuffers.data()) == VK_SUCCESS;
    }
    bool CreateSyncObjects()
    {
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (size_t i = 0; i < kMaxFramesInFlight; ++i)
        {
            if (vkCreateSemaphore(m_device, &si, nullptr, &m_imageAvailableSem[i]) != VK_SUCCESS ||
                vkCreateSemaphore(m_device, &si, nullptr, &m_renderFinishedSem[i]) != VK_SUCCESS ||
                vkCreateFence(m_device, &fi, nullptr, &m_inFlightFences[i]) != VK_SUCCESS)
            {
                return false;
            }
        }
        return true;
    }
    SDL_Window *m_window = nullptr;
    std::string m_gameRoot;
    IConsole *m_console = nullptr;
    VkTextureCache m_texCache;
    VkModelCache m_modelCache;
    bool m_imguiInitialized = false;
    VkDescriptorPool m_imguiPool = VK_NULL_HANDLE;
    float m_playerHealth = 100.0f;
    char m_consoleInput[256]{};
    VkInstance m_instance = VK_NULL_HANDLE;
    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    uint32_t m_gfxFamily = 0;
    uint32_t m_presentFamily = 0;
    VkQueue m_graphicsQueue = VK_NULL_HANDLE;
    VkQueue m_presentQueue = VK_NULL_HANDLE;
    VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
    VkFormat m_swapchainFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D m_swapchainExtent{};
    std::vector<VkImage> m_swapchainImages;
    std::vector<VkImageView> m_swapchainImageViews;
    VkFormat m_depthFormat = VK_FORMAT_D32_SFLOAT;
    VkImage m_depthImage = VK_NULL_HANDLE;
    VkDeviceMemory m_depthMemory = VK_NULL_HANDLE;
    VkImageView m_depthImageView = VK_NULL_HANDLE;
    VkRenderPass m_renderPass = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> m_framebuffers;
    VkDescriptorSetLayout m_texSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_worldPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_worldPipeline = VK_NULL_HANDLE;
    VkPipelineLayout m_entityPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_entityPipeline = VK_NULL_HANDLE;
    VkPipelineLayout m_modelPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_modelPipeline = VK_NULL_HANDLE;
    VkBuffer m_mapVB = VK_NULL_HANDLE;
    VkDeviceMemory m_mapVBMem = VK_NULL_HANDLE;
    VkBuffer m_mapIB = VK_NULL_HANDLE;
    VkDeviceMemory m_mapIBMem = VK_NULL_HANDLE;
    uint32_t m_mapVertexCount = 0;
    uint32_t m_mapIndexCount = 0;
    bool m_mapUploaded = false;
    std::vector<VkMapDrawGroup> m_drawGroups;
    VkBuffer m_cubeVB = VK_NULL_HANDLE;
    VkDeviceMemory m_cubeVBMem = VK_NULL_HANDLE;
    VkBuffer m_cubeIB = VK_NULL_HANDLE;
    VkDeviceMemory m_cubeIBMem = VK_NULL_HANDLE;
    std::vector<GameRenderBoxPOD> m_frameBoxes;
    std::vector<CachedStaticModel> m_frameModels;
    GameRenderSnapshotPOD m_snapshot{};
    bool m_hasSnapshot = false;
    glm::mat4 m_view{1.0f};
    glm::mat4 m_proj{1.0f};
    glm::vec3 m_camPos{0.0f};
    VkCommandPool m_cmdPool = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> m_cmdBuffers;
    VkSemaphore m_imageAvailableSem[kMaxFramesInFlight]{};
    VkSemaphore m_renderFinishedSem[kMaxFramesInFlight]{};
    VkFence m_inFlightFences[kMaxFramesInFlight]{};
    size_t m_currentFrame = 0;
    uint32_t m_imageIndex = 0;
    bool m_minimized = false;

    std::vector<DebugLine> m_debugLines;

    struct VkParticle {
        glm::vec3 pos{0.0f};
        glm::vec3 vel{0.0f};
        float life = 0.0f;
        float maxLife = 1.0f;
        float sizeStart = 10.0f;
        float sizeEnd = 20.0f;
        float colorStart[4] = {1,1,1,1};
        float colorEnd[4]   = {1,1,1,0};
        float drag = 0.0f;
        float gravity = 0.0f;
    };
    std::vector<VkParticle> m_particles;

    VkPipeline       m_particlePipeline = VK_NULL_HANDLE;
    VkPipelineLayout m_particleLayout   = VK_NULL_HANDLE;
    VkBuffer         m_particleVB       = VK_NULL_HANDLE;
    VkDeviceMemory   m_particleVBMem    = VK_NULL_HANDLE;
    uint32_t         m_particleVBCap    = 0;
    VkImage          m_particleTex      = VK_NULL_HANDLE;
    VkDeviceMemory   m_particleTexMem   = VK_NULL_HANDLE;
    VkImageView      m_particleTexView  = VK_NULL_HANDLE;
    VkSampler        m_particleSampler  = VK_NULL_HANDLE;
    VkDescriptorSet  m_particleDescSet  = VK_NULL_HANDLE;

    bool CreateParticlePipeline() {
        // VS/FS 从 kParticleVertSpv/kParticleFragSpv 创建 module
        VkShaderModule vs = CreateShaderModuleFromMemory(kParticleVertSpv, kParticleVertSpv_size);
        VkShaderModule fs = CreateShaderModuleFromMemory(kParticleFragSpv, kParticleFragSpv_size);
        if (!vs || !fs) return false;

        VkVertexInputBindingDescription binding{0, 12 * sizeof(float), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[5]{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    0},   // pos
            {1, 0, VK_FORMAT_R32G32_SFLOAT,       12},  // corner
            {2, 0, VK_FORMAT_R32G32_SFLOAT,       20},  // uv
            {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 28},  // color
            {4, 0, VK_FORMAT_R32_SFLOAT,          44},  // size
        };

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main", nullptr};
        stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", nullptr};

        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = 5;
        vi.pVertexAttributeDescriptions = attrs;

        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vps.viewportCount = 1; vps.scissorCount = 1;

        VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynState{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynState.dynamicStateCount = 2; dynState.pDynamicStates = dyn;

        VkPipelineRasterizationStateCreateInfo rast{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rast.polygonMode = VK_POLYGON_MODE_FILL;
        rast.cullMode = VK_CULL_MODE_NONE;   // 粒子双面
        rast.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rast.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = VK_TRUE;
        ds.depthWriteEnable = VK_FALSE;   // 粒子不写深度
        ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        VkPipelineColorBlendAttachmentState ba{};
        ba.blendEnable = VK_TRUE;
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        ba.colorBlendOp = VK_BLEND_OP_ADD;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        ba.alphaBlendOp = VK_BLEND_OP_ADD;
        ba.colorWriteMask = 0xF;

        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1; cb.pAttachments = &ba;

        VkPushConstantRange pc{};
        pc.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pc.size = sizeof(WorldPushConstants) + sizeof(glm::mat4) * 2; // uView+uProj = 128
        // 不，uView+uProj = 128 字节，push constant 128 —— 对

        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &m_texSetLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &pc;

        if (vkCreatePipelineLayout(m_device, &pl, nullptr, &m_particleLayout) != VK_SUCCESS) {
            vkDestroyShaderModule(m_device, vs, nullptr);
            vkDestroyShaderModule(m_device, fs, nullptr);
            return false;
        }

        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount = 2; ci.pStages = stages;
        ci.pVertexInputState = &vi;
        ci.pInputAssemblyState = &ia;
        ci.pViewportState = &vps;
        ci.pRasterizationState = &rast;
        ci.pMultisampleState = &msaa;
        ci.pDepthStencilState = &ds;
        ci.pColorBlendState = &cb;
        ci.pDynamicState = &dynState;
        ci.layout = m_particleLayout;
        ci.renderPass = m_renderPass;
        ci.subpass = 0;

        VkResult r = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &m_particlePipeline);
        vkDestroyShaderModule(m_device, vs, nullptr);
        vkDestroyShaderModule(m_device, fs, nullptr);
        return r == VK_SUCCESS;
    }

    bool CreateParticleTexture() {
        const int S = 64;
        std::vector<uint8_t> data(S * S * 4);
        for (int y = 0; y < S; ++y) {
            for (int x = 0; x < S; ++x) {
                float dx = (x + 0.5f) / S * 2.0f - 1.0f;
                float dy = (y + 0.5f) / S * 2.0f - 1.0f;
                float r = std::sqrt(dx * dx + dy * dy);
                float a = std::max(0.0f, 1.0f - r);
                a = a * a;
                size_t i = (size_t)(y * S + x) * 4;
                data[i + 0] = 255; data[i + 1] = 255; data[i + 2] = 255;
                data[i + 3] = (uint8_t)(a * 255.0f);
            }
        }

        // 创建 image（host visible + linear，或者 staging copy）
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = VK_FORMAT_R8G8B8A8_UNORM;
        ii.extent = {S, S, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(m_device, &ii, nullptr, &m_particleTex) != VK_SUCCESS) return false;

        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(m_device, m_particleTex, &req);
        uint32_t memType = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (memType == UINT32_MAX) return false;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memType;
        if (vkAllocateMemory(m_device, &ai, nullptr, &m_particleTexMem) != VK_SUCCESS) return false;
        vkBindImageMemory(m_device, m_particleTex, m_particleTexMem, 0);

        // 通过 staging buffer 上传
        VkBuffer stagingBuf = VK_NULL_HANDLE;
        VkDeviceMemory stagingMem = VK_NULL_HANDLE;
        if (!CreateBuffer(data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          stagingBuf, stagingMem)) return false;
        void* mapped = nullptr;
        vkMapMemory(m_device, stagingMem, 0, data.size(), 0, &mapped);
        memcpy(mapped, data.data(), data.size());
        vkUnmapMemory(m_device, stagingMem);

        // 一次性上传：需要 cmd buffer
        VkCommandBuffer cmd = m_cmdBuffers[0];
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &bi);

        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = 0;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.image = m_particleTex;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &b);

        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {S, S, 1};
        vkCmdCopyBufferToImage(cmd, stagingBuf, m_particleTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &b);

        vkEndCommandBuffer(cmd);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        vkQueueSubmit(m_graphicsQueue, 1, &si, VK_NULL_HANDLE);
        vkQueueWaitIdle(m_graphicsQueue);

        DestroyBuffer(stagingBuf, stagingMem);

        // ImageView
        VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        iv.image = m_particleTex;
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = VK_FORMAT_R8G8B8A8_UNORM;
        iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(m_device, &iv, nullptr, &m_particleTexView) != VK_SUCCESS) return false;

        // Sampler
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = VK_FILTER_LINEAR;
        sci.minFilter = VK_FILTER_LINEAR;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (vkCreateSampler(m_device, &sci, nullptr, &m_particleSampler) != VK_SUCCESS) return false;

        return true;
    }
    
    VkDescriptorPool m_particlePool = VK_NULL_HANDLE;

    bool CreateParticleDescriptorSet() {
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
        VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pci.maxSets = 1;
        pci.poolSizeCount = 1;
        pci.pPoolSizes = &ps;
        if (vkCreateDescriptorPool(m_device, &pci, nullptr, &m_particlePool) != VK_SUCCESS) return false;

        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_particlePool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &m_texSetLayout;
        if (vkAllocateDescriptorSets(m_device, &ai, &m_particleDescSet) != VK_SUCCESS) return false;

        VkDescriptorImageInfo imgInfo{};
        imgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imgInfo.imageView = m_particleTexView;
        imgInfo.sampler = m_particleSampler;

        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_particleDescSet;
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &imgInfo;
        vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
        return true;
    }

    void RenderParticles(VkCommandBuffer cmd) {
        if (m_particles.empty() || m_particlePipeline == VK_NULL_HANDLE) return;

        // 1. 构建 VB 数据
        std::vector<float> buf;
        buf.reserve(m_particles.size() * 6 * 12);
        static const float corners[6][2] = {{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}};
        static const float uvs[6][2] = {{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
        for (const auto& p : m_particles) {
            float t = 1.0f - (p.life / std::max(p.maxLife, 0.001f));
            float size = p.sizeStart + (p.sizeEnd - p.sizeStart) * t;
            float r = p.colorStart[0] + (p.colorEnd[0] - p.colorStart[0]) * t;
            float g = p.colorStart[1] + (p.colorEnd[1] - p.colorStart[1]) * t;
            float b = p.colorStart[2] + (p.colorEnd[2] - p.colorStart[2]) * t;
            float a = p.colorStart[3] + (p.colorEnd[3] - p.colorStart[3]) * t;
            for (int k = 0; k < 6; ++k) {
                buf.push_back(p.pos.x); buf.push_back(p.pos.y); buf.push_back(p.pos.z);
                buf.push_back(corners[k][0]); buf.push_back(corners[k][1]);
                buf.push_back(uvs[k][0]); buf.push_back(uvs[k][1]);
                buf.push_back(r); buf.push_back(g); buf.push_back(b); buf.push_back(a);
                buf.push_back(size);
            }
        }

        VkDeviceSize vbBytes = buf.size() * sizeof(float);
        if (!m_particleVB || m_particleVBCap < vbBytes) {
            DestroyBuffer(m_particleVB, m_particleVBMem);
            if (!CreateBuffer(vbBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              m_particleVB, m_particleVBMem)) return;
            m_particleVBCap = (uint32_t)vbBytes;
        }
        void* mapped = nullptr;
        vkMapMemory(m_device, m_particleVBMem, 0, vbBytes, 0, &mapped);
        memcpy(mapped, buf.data(), vbBytes);
        vkUnmapMemory(m_device, m_particleVBMem);

        // 2. 绑定
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_particlePipeline);
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &m_particleVB, &offset);

        // 3. PushConstants: uView + uProj
        struct ParticlePush { glm::mat4 view; glm::mat4 proj; };
        ParticlePush pp{m_view, m_proj};
        vkCmdPushConstants(cmd, m_particleLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pp), &pp);

        // 4. Descriptor
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_particleLayout,
                                0, 1, &m_particleDescSet, 0, nullptr);

        // 5. Draw
        vkCmdDraw(cmd, (uint32_t)(m_particles.size() * 6), 1, 0, 0);
    }

    static float rnd01() { return (float)(rand() % 10000) / 10000.0f; }

    void SpawnSparkP(const glm::vec3& pos, int count) {
        for (int i = 0; i < count; ++i) {
            VkParticle p;
            p.pos = pos + glm::vec3((rnd01() - 0.5f) * 10.0f, 0.0f, (rnd01() - 0.5f) * 10.0f);
            p.vel = glm::vec3((rnd01() - 0.5f) * 200.0f, 100.0f + rnd01() * 200.0f, (rnd01() - 0.5f) * 200.0f);
            p.life = 0.2f + rnd01() * 0.3f;
            p.maxLife = p.life;
            p.sizeStart = 4.0f;
            p.sizeEnd = 1.0f;
            p.colorStart[0] = 1.0f; p.colorStart[1] = 0.9f; p.colorStart[2] = 0.5f; p.colorStart[3] = 1.0f;
            p.colorEnd[0]   = 1.0f; p.colorEnd[1]   = 0.4f; p.colorEnd[2]   = 0.1f; p.colorEnd[3]   = 0.0f;
            p.drag = 1.0f;
            p.gravity = -600.0f;
            if (m_particles.size() < 4096) m_particles.push_back(p);
        }
    }

    void SpawnFireP(const glm::vec3& pos, const glm::vec3& dir, float scale, int count) {
        for (int i = 0; i < count; ++i) {
            VkParticle p;
            float spread = 6.0f * scale;
            p.pos = pos + glm::vec3((rnd01() - 0.5f) * spread,
                                    (rnd01() - 0.5f) * 3.0f * scale,
                                    (rnd01() - 0.5f) * spread);
            p.vel = dir * (80.0f + rnd01() * 60.0f) * scale
                  + glm::vec3((rnd01() - 0.5f) * 25.0f * scale, 0.0f, (rnd01() - 0.5f) * 25.0f * scale);
            p.life = 0.35f + rnd01() * 0.35f;
            p.maxLife = p.life;
            p.sizeStart = 4.0f * scale;
            p.sizeEnd = 12.0f * scale;
            p.colorStart[0] = 1.0f; p.colorStart[1] = 0.7f; p.colorStart[2] = 0.2f; p.colorStart[3] = 0.7f;
            p.colorEnd[0]   = 0.3f; p.colorEnd[1]   = 0.05f; p.colorEnd[2]   = 0.0f; p.colorEnd[3]   = 0.0f;
            p.drag = 0.5f;
            p.gravity = 40.0f;
            if (m_particles.size() < 4096) m_particles.push_back(p);
        }
    }

    void SpawnSteamP(const glm::vec3& pos, const glm::vec3& dir, float scale, int count) {
        for (int i = 0; i < count; ++i) {
            VkParticle p;
            float spread = 8.0f * scale;
            p.pos = pos + glm::vec3((rnd01() - 0.5f) * spread, 0.0f, (rnd01() - 0.5f) * spread);
            p.vel = dir * (30.0f + rnd01() * 30.0f) * scale
                  + glm::vec3((rnd01() - 0.5f) * 20.0f * scale, 0.0f, (rnd01() - 0.5f) * 20.0f * scale);
            p.life = 1.0f + rnd01() * 1.0f;
            p.maxLife = p.life;
            p.sizeStart = 12.0f * scale;
            p.sizeEnd = 40.0f * scale;
            p.colorStart[0] = 0.85f; p.colorStart[1] = 0.85f; p.colorStart[2] = 0.9f; p.colorStart[3] = 0.4f;
            p.colorEnd[0]   = 0.85f; p.colorEnd[1]   = 0.85f; p.colorEnd[2]   = 0.9f; p.colorEnd[3]   = 0.0f;
            p.drag = 0.3f;
            p.gravity = 10.0f;
            if (m_particles.size() < 4096) m_particles.push_back(p);
        }
    }

    VkTexture m_skyboxTex{};
    VkPipeline m_skyboxPipeline = VK_NULL_HANDLE;
    VkPipelineLayout m_skyboxPipelineLayout = VK_NULL_HANDLE;
    VkBuffer m_skyboxVB = VK_NULL_HANDLE;
    VkDeviceMemory m_skyboxVBMem = VK_NULL_HANDLE;
    std::string m_skyName;

    bool CreateSkyboxVertexBuffer() {
        float skyVerts[] = {
            -1,-1,-1, 1,-1,-1, 1,1,-1, 1,1,-1, -1,1,-1, -1,-1,-1,
            -1,-1, 1, 1,-1, 1, 1,1, 1, 1,1, 1, -1,1, 1, -1,-1, 1,
            -1, 1, 1,-1, 1,-1,-1,-1,-1,-1,-1,-1,-1,-1, 1,-1, 1, 1,
            1, 1, 1, 1, 1,-1, 1,-1,-1, 1,-1,-1, 1,-1, 1, 1, 1, 1,
            -1,-1,-1, 1,-1,-1, 1,-1, 1, 1,-1, 1,-1,-1, 1,-1,-1,-1,
            -1, 1,-1, 1, 1,-1, 1, 1, 1, 1, 1, 1,-1, 1, 1,-1, 1,-1
        };
        if (!CreateBuffer(sizeof(skyVerts), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        m_skyboxVB, m_skyboxVBMem)) return false;
        void* mapped = nullptr;
        vkMapMemory(m_device, m_skyboxVBMem, 0, sizeof(skyVerts), 0, &mapped);
        memcpy(mapped, skyVerts, sizeof(skyVerts));
        vkUnmapMemory(m_device, m_skyboxVBMem);
        return true;
    }

    bool CreateSkyboxPipeline() {
        VkVertexInputBindingDescription binding{0, 3*sizeof(float), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[1]{{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}};

        VkShaderModule vs = CreateShaderModuleFromMemory(kSkyboxVertSpv, kSkyboxVertSpv_size);
        VkShaderModule fs = CreateShaderModuleFromMemory(kSkyboxFragSpv, kSkyboxFragSpv_size);
        if (!vs || !fs) return false;

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main", nullptr};
        stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", nullptr};

        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = 1; vi.pVertexAttributeDescriptions = attrs;

        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vps.viewportCount = 1; vps.scissorCount = 1;

        VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynState{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynState.dynamicStateCount = 2; dynState.pDynamicStates = dyn;

        VkPipelineRasterizationStateCreateInfo rast{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rast.polygonMode = VK_POLYGON_MODE_FILL;
        rast.cullMode = VK_CULL_MODE_NONE;
        rast.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rast.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = VK_TRUE;
        ds.depthWriteEnable = VK_FALSE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        VkPipelineColorBlendAttachmentState ba{};
        ba.colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1; cb.pAttachments = &ba;

        VkPushConstantRange pcr{};
        pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pcr.size = sizeof(glm::mat4) * 2; // 128

        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &m_texSetLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &pcr;
        if (vkCreatePipelineLayout(m_device, &pl, nullptr, &m_skyboxPipelineLayout) != VK_SUCCESS) return false;

        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount = 2; ci.pStages = stages;
        ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vps;
        ci.pRasterizationState = &rast; ci.pMultisampleState = &msaa; ci.pDepthStencilState = &ds;
        ci.pColorBlendState = &cb; ci.pDynamicState = &dynState;
        ci.layout = m_skyboxPipelineLayout;
        ci.renderPass = m_renderPass; ci.subpass = 0;

        VkResult r = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &m_skyboxPipeline);
        vkDestroyShaderModule(m_device, vs, nullptr);
        vkDestroyShaderModule(m_device, fs, nullptr);
        return r == VK_SUCCESS;
    }

};
extern "C" RETRO_API IRenderer *CreateRenderer() { return new VkRendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer *p) { delete p; }