#include "IRenderer.h"
#include "RetroAPI.h"
#include "TextureCache.h"
#include "ModelLoader.h"
#include "AnimationHelper.h"
#include "ImGuiBackend.h"
#include "IConsole.h"
#include "ParticleSystem.h"

#include <iostream>
#include <vector>
#include <unordered_map>
#include <filesystem>
#include <algorithm>
#include <GL/glew.h>
#ifdef _MSC_VER
#include "SDL.h"
#else
#include <SDL2/SDL.h>
#endif
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
// ImGui 核心与后端
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"

#include "engine_shaders.h"

struct AnimatedModel {
    std::vector<Mesh> meshes;
    std::unordered_map<std::string, BoneInfo> boneMap;
    int boneCounter = 0;
    std::vector<Animation> anims;
    const aiScene* scene = nullptr;
};

class RendererImpl : public IRenderer {
public:
    bool Init(void* nativeWindow) override {
        SDL_Window* window = (SDL_Window*)nativeWindow;
        if (!window) return false;

        // 创建 GL 上下文
        m_glContext = SDL_GL_CreateContext(window);
        if (!m_glContext) {
            std::cerr << "[Renderer] Failed to create GL context\n";
            return false;
        }
        SDL_GL_MakeCurrent(window, m_glContext);
        SDL_GL_SetSwapInterval(1);

        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK) {
            std::cerr << "[Renderer] glewInit failed\n";
            return false;
        }

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT); // 如果画面是反的，改成 GL_BACK
        glClearColor(0.2f, 0.2f, 0.2f, 1.0f);

        // 编译 Shader
        CompileShaders();
        CompileEntityShader();

        TextureCache::Init();

        // 创建 1x1 白色贴图用于保底
        glGenTextures(1, &m_whiteTex);
        glBindTexture(GL_TEXTURE_2D, m_whiteTex);
        uint32_t whitePixel = 0xFFFFFFFF;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &whitePixel);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE); // 先彻底关掉

        // 初始化 ImGui
        InitImGuiBackend(window, m_glContext);

        // 初始化实体渲染资源（Cube 和 Shader）
        InitEntityRenderResources();

        auto compile_shader = [](GLenum type, const char* src) {
            GLuint s = glCreateShader(type); 
            glShaderSource(s, 1, &src, nullptr); 
            glCompileShader(s); 
            // 可以加个错误检查
            GLint success;
            glGetShaderiv(s, GL_COMPILE_STATUS, &success);
            if (!success) {
                char infoLog[512];
                glGetShaderInfoLog(s, 512, nullptr, infoLog);
                printf("[Shader] Compile error: %s\n", infoLog);
            }
            return s;
        };        
        auto link_program = [&](const char* vs_src, const char* fs_src) {
            GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
            GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
            GLuint prog = glCreateProgram();
            glAttachShader(prog, vs); glAttachShader(prog, fs); glLinkProgram(prog);
            glDeleteShader(vs); glDeleteShader(fs);
            return prog;
        };

        // 1. 用于静态模型（木箱）的极简 Shader
        m_staticModelProgram = link_program(Shaders::entity_model_vert, Shaders::entity_model_frag);
        
        // 2. 用于骨骼动画（丧尸）的蒙皮 Shader
        m_modelProgram = link_program(Shaders::entity_skinned_vert, Shaders::entity_model_frag);

        m_weaponProgram = link_program(Shaders::entity_skinned_vert, Shaders::game_weapon_skinned_frag);

        // particle system
        m_particles.Init();

        // skybox
        m_skyboxProgram = link_program(Shaders::skybox_vert, Shaders::skybox_frag);
        {
            float skyVerts[] = {
                -1,-1,-1,  1,-1,-1,  1, 1,-1,  1, 1,-1, -1, 1,-1, -1,-1,-1,
                -1,-1, 1,  1,-1, 1,  1, 1, 1,  1, 1, 1, -1, 1, 1, -1,-1, 1,
                -1, 1, 1, -1, 1,-1, -1,-1,-1, -1,-1,-1, -1,-1, 1, -1, 1, 1,
                 1, 1, 1,  1, 1,-1,  1,-1,-1,  1,-1,-1,  1,-1, 1,  1, 1, 1,
                -1,-1,-1,  1,-1,-1,  1,-1, 1,  1,-1, 1, -1,-1, 1, -1,-1,-1,
                -1, 1,-1,  1, 1,-1,  1, 1, 1,  1, 1, 1, -1, 1, 1, -1, 1,-1
            };
            glGenVertexArrays(1, &m_skyboxVAO);
            glGenBuffers(1, &m_skyboxVBO);
            glBindVertexArray(m_skyboxVAO);
            glBindBuffer(GL_ARRAY_BUFFER, m_skyboxVBO);
            glBufferData(GL_ARRAY_BUFFER, sizeof(skyVerts), skyVerts, GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
            glBindVertexArray(0);
        }

        std::cout << "[Renderer] Initialized OpenGL " << glGetString(GL_VERSION) << "\n";
        return true;
    }

    void Shutdown() override {
        if (m_mapVAO) glDeleteVertexArrays(1, &m_mapVAO);
        if (m_mapVBO) glDeleteBuffers(1, &m_mapVBO);
        if (m_mapEBO) glDeleteBuffers(1, &m_mapEBO);
        if (m_shaderProgram) glDeleteProgram(m_shaderProgram);

        ShutdownImGuiBackend();

        m_particles.Shutdown();

        if (m_skyboxVBO) glDeleteBuffers(1, &m_skyboxVBO);
        if (m_skyboxVAO) glDeleteVertexArrays(1, &m_skyboxVAO);
        if (m_skyboxProgram) glDeleteProgram(m_skyboxProgram);

        SDL_GL_DeleteContext(m_glContext);
    }

    void BeginFrame(int width, int height) override {
        m_width = width;
        m_height = height;
        glViewport(0, 0, width, height);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // 1. 开始 ImGui 帧
        BeginImGuiFrame();

        // 2. 调试面板
        ImGui::Begin("Debug Window");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Camera Pos: %.1f, %.1f, %.1f", m_camPos.x, m_camPos.y, m_camPos.z);
        if (m_hasMap) ImGui::Text("Map Indices: %u", m_mapIndexCount);
        ImGui::End();

        // 控制台
        if (m_console && m_console->IsVisible()) {
            ImGui::SetNextWindowSize(ImVec2(width * 0.8f, height * 0.4f), ImGuiCond_FirstUseEver);
            ImGui::Begin("Console");
            int count = m_console->GetLogCount();
            for (int i = 0; i < count; ++i) {
                ImGui::TextUnformatted(m_console->GetLogLine(i));
            }
            // 👇 当前输入行
            ImGui::Separator();
            ImGui::Text("> %s", m_console->GetInputBuffer()); // 如果 IConsole 还没暴露这个
            ImGui::End();
        }

        // 3. 画准星和血量
        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        float cx = width * 0.5f;
        float cy = height * 0.5f;
        
        // 准星
        ImU32 crossColor = IM_COL32(50, 255, 50, 255);
        drawList->AddLine(ImVec2(cx - 8, cy), ImVec2(cx + 8, cy), crossColor, 2.0f);
        drawList->AddLine(ImVec2(cx, cy - 8), ImVec2(cx, cy + 8), crossColor, 2.0f);

        // 血量
        char hpText[32];
        snprintf(hpText, sizeof(hpText), "HP: %.0f", m_playerHealth);
        drawList->AddText(ImVec2(24.0f, height - 42.0f), IM_COL32(255, 50, 50, 255), hpText);
    }

    void SubmitMap(const float* verts, uint32_t nv, 
                   const uint32_t* indices, uint32_t ni,
                   const MapMaterialGroupPOD* groups, uint32_t groupCount) override {
        // 1. Clean up previous map GPU resources and material batches
        if (m_mapVAO) { glDeleteVertexArrays(1, &m_mapVAO); m_mapVAO = 0; }
        if (m_mapVBO) { glDeleteBuffers(1, &m_mapVBO); m_mapVBO = 0; }
        if (m_mapEBO) { glDeleteBuffers(1, &m_mapEBO); m_mapEBO = 0; }
        m_materialGroups.clear();
        m_mapIndexCount = 0;
        m_hasMap = false;

        if (!verts || nv == 0 || !indices || ni == 0) {
            return;
        }

        m_mapIndexCount = ni;

        glGenVertexArrays(1, &m_mapVAO);
        glGenBuffers(1, &m_mapVBO);
        glGenBuffers(1, &m_mapEBO);

        glBindVertexArray(m_mapVAO);
        
        glBindBuffer(GL_ARRAY_BUFFER, m_mapVBO);
        glBufferData(GL_ARRAY_BUFFER, nv * 11 * sizeof(float), verts, GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_mapEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, ni * sizeof(uint32_t), indices, GL_STATIC_DRAW);

        GLsizei stride = 11 * sizeof(float);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, stride, (void*)(9 * sizeof(float)));

        glBindVertexArray(0);

        // 2. Rebuild material groups for the new map
        m_materialGroups.reserve(groupCount);
        for (uint32_t i = 0; i < groupCount; ++i) {
            MaterialGroup g;
            g.indexOffset = groups[i].indexOffset;
            g.indexCount = groups[i].indexCount;
            g.textureId = TextureCache::GetTexture(groups[i].name); 
            m_materialGroups.push_back(g);
        }

        m_hasMap = true;
        std::cout << "[Renderer] Uploaded map to GPU: " 
                  << nv << " verts, " 
                  << ni << " indices, "
                  << groupCount << " material groups.\n";
    }

    void SubmitStaticModels(const StaticModelDrawItem* items, uint32_t count) override {
        m_staticPropDrawList.clear();
        if (!items || count == 0) return;

        m_staticPropDrawList.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            if (!items[i].modelPath || !items[i].modelPath[0]) continue;
            OwnedStaticModelItem owned{};
            owned.modelPath = items[i].modelPath;
            std::memcpy(glm::value_ptr(owned.model), items[i].model, sizeof(float) * 16);
            m_staticPropDrawList.push_back(std::move(owned));
        }
    }

    void SubmitGameSnapshot(const GameRenderSnapshotPOD* snap) override {
        // 不要再执行 assign 了，只拷贝武器数据
        m_weaponSnapshot = *snap; 
    }

    void SubmitImGui(void* imDrawData) override {
        // 暂时由 Renderer 内部管理 ImGui，所以不在这里画
    }

    void EndFrame() override {
        if (m_skyboxTex && m_skyboxProgram) {
            glDepthMask(GL_FALSE);
            glDepthFunc(GL_LEQUAL);
            glDisable(GL_CULL_FACE);
            glUseProgram(m_skyboxProgram);
            glUniformMatrix4fv(glGetUniformLocation(m_skyboxProgram, "uView"), 1, GL_FALSE, glm::value_ptr(m_view));
            glUniformMatrix4fv(glGetUniformLocation(m_skyboxProgram, "uProjection"), 1, GL_FALSE, glm::value_ptr(m_proj));
            glUniform1i(glGetUniformLocation(m_skyboxProgram, "uSkybox"), 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_CUBE_MAP, m_skyboxTex);
            glBindVertexArray(m_skyboxVAO);
            glDrawArrays(GL_TRIANGLES, 0, 36);
            glBindVertexArray(0);
            glUseProgram(0);
            glDepthFunc(GL_LESS);
            glDepthMask(GL_TRUE);
        }

        if (m_hasMap) {
            glUseProgram(m_shaderProgram);

            GLint mvpLoc = glGetUniformLocation(m_shaderProgram, "uMVP");
            glUniformMatrix4fv(mvpLoc, 1, GL_FALSE, glm::value_ptr(m_mvp));
            glm::mat4 model = glm::mat4(1.0f);
            glUniformMatrix4fv(glGetUniformLocation(m_shaderProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(model));
            glUniform1i(glGetUniformLocation(m_shaderProgram, "uTex"), 0);
            glActiveTexture(GL_TEXTURE0);

            // ===== 动态光（数组 uniform，统一用 [0] 查首地址，一次性传 8 个） =====
            int dynCount = (int)std::min<size_t>(m_dynamicLights.size(), 8);
            glUniform1i(glGetUniformLocation(m_shaderProgram, "uDynLightCount"), dynCount);

            float posArr[8 * 3]   = {};
            float colArr[8 * 3]   = {};
            float dirArr[8 * 3]   = {};
            float radArr[8]       = {};
            float intenArr[8]     = {};
            float innerCosArr[8]  = {};
            float outerCosArr[8]  = {};

            for (int i = 0; i < dynCount; ++i) {
                posArr[i * 3 + 0] = m_dynamicLights[i].pos[0];
                posArr[i * 3 + 1] = m_dynamicLights[i].pos[1];
                posArr[i * 3 + 2] = m_dynamicLights[i].pos[2];
                colArr[i * 3 + 0] = m_dynamicLights[i].color[0];
                colArr[i * 3 + 1] = m_dynamicLights[i].color[1];
                colArr[i * 3 + 2] = m_dynamicLights[i].color[2];
                dirArr[i * 3 + 0] = m_dynamicLights[i].dir[0];
                dirArr[i * 3 + 1] = m_dynamicLights[i].dir[1];
                dirArr[i * 3 + 2] = m_dynamicLights[i].dir[2];
                radArr[i]         = m_dynamicLights[i].radius;
                intenArr[i]       = m_dynamicLights[i].intensity;
                innerCosArr[i]    = m_dynamicLights[i].innerCos;
                outerCosArr[i]    = m_dynamicLights[i].outerCos;
            }

            glUniform3fv(glGetUniformLocation(m_shaderProgram, "uDynLightPos[0]"), 8, posArr);
            glUniform3fv(glGetUniformLocation(m_shaderProgram, "uDynLightColor[0]"), 8, colArr);
            glUniform3fv(glGetUniformLocation(m_shaderProgram, "uDynLightDir[0]"), 8, dirArr);
            glUniform1fv(glGetUniformLocation(m_shaderProgram, "uDynLightRadius[0]"), 8, radArr);
            glUniform1fv(glGetUniformLocation(m_shaderProgram, "uDynLightIntensity[0]"), 8, intenArr);
            glUniform1fv(glGetUniformLocation(m_shaderProgram, "uDynLightInnerCos[0]"), 8, innerCosArr);
            glUniform1fv(glGetUniformLocation(m_shaderProgram, "uDynLightOuterCos[0]"), 8, outerCosArr);
            // ===== 动态光结束 =====

            glBindVertexArray(m_mapVAO);

            for (const auto& g : m_materialGroups) {
                glBindTexture(GL_TEXTURE_2D, g.textureId);
                glDrawElements(GL_TRIANGLES, g.indexCount, GL_UNSIGNED_INT,
                               (void*)(g.indexOffset * sizeof(uint32_t)));
            }

            glBindVertexArray(0);
            glUseProgram(0);
        }

        // ==========================================
        // 2. 渲染静态模型 (prop_static)  <--- INSERT HERE
        // ==========================================
        if (!m_staticPropDrawList.empty()) {
            glUseProgram(m_modelProgram);
            static const std::vector<glm::mat4> kIdentityBones(100, glm::mat4(1.0f));
            glUniformMatrix4fv(glGetUniformLocation(m_modelProgram, "uBones"), 100, GL_FALSE, glm::value_ptr(kIdentityBones[0]));
            UploadLightingUniforms(m_modelProgram);

            for (const auto& prop : m_staticPropDrawList) {
                const auto& model = GetOrLoadAnimatedModel(prop.modelPath);
                if (model.meshes.empty()) continue;

                glm::mat4 mvp = m_mvp * prop.model;
                glUniformMatrix4fv(glGetUniformLocation(m_modelProgram, "uMVP"), 1, GL_FALSE, glm::value_ptr(mvp));
                glUniformMatrix4fv(glGetUniformLocation(m_modelProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(prop.model));

                for (const auto& mesh : model.meshes) {
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, mesh.textureID ? mesh.textureID : m_whiteTex);
                    glUniform1i(glGetUniformLocation(m_modelProgram, "uTex"), 0);

                    glBindVertexArray(mesh.VAO);
                    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, 0);
                }
            }
            glBindVertexArray(0);
            glUseProgram(0);
        }

        // 1. 获取全局时间
        float globalTime = (float)SDL_GetTicks() / 1000.0f;

        for (const auto& box : m_renderBoxes) {
            std::string modelName = box.modelName;
            if (modelName.empty()) continue;

            // 懒加载
            const auto& model = GetOrLoadAnimatedModel(modelName);

            if (model.meshes.empty()) continue;

            // 1. 激活骨骼 Shader
            glUseProgram(m_modelProgram);

            // 2. 根据旧代码，计算真实的世界矩阵
            // 注意：如果丧尸悬空或者沉入地下，可以微调这个 + 10.0f 的偏移量
            //glm::vec3 feetPos = glm::vec3(box.center[0], box.center[1] - box.halfExtents[1], box.center[2]);
            glm::vec3 feetPos = glm::vec3(box.center[0], box.center[1], box.center[2]);
            if (box.entityType == 3) {
                feetPos.y -= box.halfExtents[1];
            }

            glm::mat4 modelMat = glm::mat4(1.0f);
            modelMat = glm::translate(modelMat, feetPos);
            modelMat = glm::rotate(modelMat, glm::radians(box.yaw), glm::vec3(0, 1, 0));
            modelMat = glm::scale(modelMat, glm::vec3(1.0f)); 

            glm::mat4 mvp = m_mvp * modelMat;
            glUniformMatrix4fv(glGetUniformLocation(m_modelProgram, "uMVP"), 1, GL_FALSE, glm::value_ptr(mvp));
            glUniformMatrix4fv(glGetUniformLocation(m_modelProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(modelMat));

            // 3. 计算骨骼动画矩阵
            std::vector<glm::mat4> boneMatrices(100, glm::mat4(1.0f));

            if (model.scene && !model.anims.empty() && box.entityType == 3) {
                // 1) 优先用实体指定的动画名
                std::string targetAnim = box.animName;
                std::transform(targetAnim.begin(), targetAnim.end(), targetAnim.begin(), ::tolower);

                // 2) 没指定则按 animState 给语义名
                if (targetAnim.empty()) {
                    switch (box.animState) {
                        case 1: targetAnim = "walk";   break;
                        case 2: targetAnim = "attack"; break;
                        case 4: targetAnim = "ragdoll"; break;
                        default: targetAnim = "idle";  break;
                    }
                }

                // 3) 按名字匹配（不区分大小写，子串匹配）
                int animIdx = -1;
                for (size_t a = 0; a < model.anims.size(); ++a) {
                    std::string an = model.anims[a].name;
                    std::transform(an.begin(), an.end(), an.begin(), ::tolower);
                    if (an.find(targetAnim) != std::string::npos) {
                        animIdx = (int)a;
                        break;
                    }
                }

                // 4) 找不到则回退：找 idle / Idle01，再不行用第一个
                if (animIdx < 0) {
                    for (size_t a = 0; a < model.anims.size(); ++a) {
                        std::string an = model.anims[a].name;
                        std::transform(an.begin(), an.end(), an.begin(), ::tolower);
                        if (an.find("idle") != std::string::npos) {
                            animIdx = (int)a;
                            break;
                        }
                    }
                }
                if (animIdx < 0) animIdx = 0;

                const auto& anim = model.anims[animIdx];
                float animTime = fmod(globalTime, anim.duration > 0 ? anim.duration : 1.0f);
                AnimHelper::BuildSkinningMatrices(
                    model.scene->mRootNode,
                    anim, animTime,
                    model.boneMap,
                    boneMatrices
                );
            }
            glUniformMatrix4fv(glGetUniformLocation(m_modelProgram, "uBones"), 100, GL_FALSE, glm::value_ptr(boneMatrices[0]));

            // 4. 传光照参数
            glm::vec3 sunDir   = glm::normalize(glm::vec3(-0.3f, -1.0f, -0.5f));
            glm::vec3 sunColor = glm::vec3(0.55f, 0.65f, 0.85f);
            glm::vec3 ambient  = glm::vec3(0.18f, 0.20f, 0.25f); 
            glUniform3fv(glGetUniformLocation(m_modelProgram, "uSunDir"),   1, &sunDir[0]);
            glUniform3fv(glGetUniformLocation(m_modelProgram, "uSunColor"), 1, &sunColor[0]);
            glUniform3fv(glGetUniformLocation(m_modelProgram, "uAmbient"),  1, &ambient[0]);
            glUniform3fv(glGetUniformLocation(m_modelProgram, "uCameraPos"),1, &m_camPos[0]);


            // 👇 这里加动态光 uniform（每模型都要设，因为换了 program）
            int dynCount = (int)std::min<size_t>(m_dynamicLights.size(), 8);
            glUniform1i(glGetUniformLocation(m_modelProgram, "uDynLightCount"), dynCount);
            if (dynCount > 0) {
                float posArr[24] = {};
                float colArr[24] = {};
                float radArr[8]  = {};
                float intenArr[8] = {};
                for (int i = 0; i < dynCount; ++i) {
                    posArr[i*3+0] = m_dynamicLights[i].pos[0];
                    posArr[i*3+1] = m_dynamicLights[i].pos[1];
                    posArr[i*3+2] = m_dynamicLights[i].pos[2];
                    colArr[i*3+0] = m_dynamicLights[i].color[0];
                    colArr[i*3+1] = m_dynamicLights[i].color[1];
                    colArr[i*3+2] = m_dynamicLights[i].color[2];
                    radArr[i]   = m_dynamicLights[i].radius;
                    intenArr[i] = m_dynamicLights[i].intensity;
                }
                GLint locPos = glGetUniformLocation(m_modelProgram, "uDynLightPos[0]");
                GLint locCol = glGetUniformLocation(m_modelProgram, "uDynLightColor[0]");
                GLint locRad = glGetUniformLocation(m_modelProgram, "uDynLightRadius[0]");
                GLint locInt = glGetUniformLocation(m_modelProgram, "uDynLightIntensity[0]");
                glUniform3fv(locPos, 8, posArr);
                glUniform3fv(locCol, 8, colArr);
                glUniform1fv(locRad, 8, radArr);
                glUniform1fv(locInt, 8, intenArr);
            }

            // 5. 画模型
            for (const auto& mesh : model.meshes) {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, mesh.textureID ? mesh.textureID : m_whiteTex);
                glUniform1i(glGetUniformLocation(m_modelProgram, "uTex"), 0);

                glBindVertexArray(mesh.VAO);
                glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, 0);
            }
        }


        // ==========================================
        // 3. 渲染第一人称武器
        // ==========================================
        
        if (m_weaponSnapshot.weaponModelPath[0] != '\0') {
            std::string weaponPath = m_weaponSnapshot.weaponModelPath;
            
            const auto& weapon = GetOrLoadAnimatedModel(weaponPath);
            
            if (!weapon.meshes.empty()) {
                glUseProgram(m_weaponProgram);
                UploadLightingUniforms(m_weaponProgram);

                // 关剔除
                glDisable(GL_CULL_FACE);

                std::vector<glm::mat4> gunBones(100, glm::mat4(1.0f));
                
                // 👇 核心：找到对应的动画并计算
                if (weapon.scene && !weapon.anims.empty()) {
                    std::string targetAnim = "idle"; 
                    if (m_weaponSnapshot.weaponAnimState == 1) targetAnim = "fire";
                    if (m_weaponSnapshot.weaponAnimState == 2) targetAnim = "reload";

                    int animIdx = -1;
                    for (size_t a = 0; a < weapon.anims.size(); ++a) {
                        std::string lowerName = weapon.anims[a].name;
                        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), ::tolower);
                        if (lowerName.find(targetAnim) != std::string::npos) { 
                            animIdx = (int)a; 
                            break; 
                        }
                    }

                    if (animIdx >= 0) {
                        const auto& anim = weapon.anims[animIdx];
                        float globalTime = (float)SDL_GetTicks() / 1000.0f;
                        float animTime = fmod(globalTime, anim.duration > 0 ? anim.duration : 1.0f);
                        
                        AnimHelper::BuildSkinningMatrices(
                            weapon.scene->mRootNode, 
                            anim, animTime, 
                            weapon.boneMap, 
                            gunBones
                        );
                    }
                }

                glUniformMatrix4fv(glGetUniformLocation(m_weaponProgram, "uBones"), 100, GL_FALSE, glm::value_ptr(gunBones[0]));

                // 1. 投影矩阵 (近裁剪面设为 0.01f 保证极近的枪也能显示)
                glm::mat4 gunProj = glm::perspective(glm::radians(60.0f), (float)m_width / (float)m_height, 0.01f, 100.0f);

                // 2. 模型矩阵 (完全读取快照数据)
                glm::mat4 gunBase = glm::translate(glm::mat4(1.0f), glm::vec3(m_weaponSnapshot.weaponOffset[0], m_weaponSnapshot.weaponOffset[1], m_weaponSnapshot.weaponOffset[2]));
                gunBase = glm::rotate(gunBase, glm::radians(m_weaponSnapshot.weaponRotation[0]), glm::vec3(1, 0, 0));
                gunBase = glm::rotate(gunBase, glm::radians(m_weaponSnapshot.weaponRotation[1]), glm::vec3(0, 1, 0));
                gunBase = glm::rotate(gunBase, glm::radians(m_weaponSnapshot.weaponRotation[2]), glm::vec3(0, 0, 1));
                gunBase = glm::scale(gunBase, glm::vec3(m_weaponSnapshot.weaponScale[0], m_weaponSnapshot.weaponScale[1], m_weaponSnapshot.weaponScale[2])); 

                // 3. 传入 Shader
                glm::mat4 gunMvp = gunProj * gunBase;
                glUniformMatrix4fv(glGetUniformLocation(m_weaponProgram, "uMVP"), 1, GL_FALSE, glm::value_ptr(gunMvp));
                glUniformMatrix4fv(glGetUniformLocation(m_weaponProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(gunBase));

                glm::vec3 fakeLight = glm::normalize(glm::vec3(0.0f, -1.0f, -1.0f));
                glUniform3fv(glGetUniformLocation(m_weaponProgram, "uFakeLightDir"), 1, glm::value_ptr(fakeLight));

                for (const auto& mesh : weapon.meshes) {
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, mesh.textureID ? mesh.textureID : m_whiteTex);
                    glUniform1i(glGetUniformLocation(m_weaponProgram, "uTex"), 0);

                    glBindVertexArray(mesh.VAO);
                    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, 0);
                }
                
                glUseProgram(0);
            }
        }

        // 粒子
        m_particles.Render(m_view, m_proj, m_camPos);

        if (!m_debugLines.empty()) {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            for (const auto& l : m_debugLines) {
                ImVec2 a, b;
                if (WorldToScreen(l.a, m_view, m_proj, m_width, m_height, a) &&
                    WorldToScreen(l.b, m_view, m_proj, m_width, m_height, b)) {
                    ImU32 color = IM_COL32(
                        (int)(l.color[0] * 255), (int)(l.color[1] * 255),
                        (int)(l.color[2] * 255), 255);
                    fg->AddLine(a, b, color, 2.0f);
                }
            }
        }

        EndImGuiFrame();
    }

    void SpawnSpark(const float pos[3], int count) override {
        m_particles.SpawnSpark(glm::vec3(pos[0], pos[1], pos[2]), count);
    }
    void UpdateParticles(float dt) override {
        m_particles.Update(dt);
    }
    void SpawnParticleEffect(ParticleEffect type, const float pos[3],
                            const float dir[3], float scale, int count) override {
        glm::vec3 p(pos[0], pos[1], pos[2]);
        glm::vec3 d = dir ? glm::vec3(dir[0], dir[1], dir[2]) : glm::vec3(0, 1, 0);
        switch (type) {
            case ParticleEffect::Spark: m_particles.SpawnSpark(p, count); break;
            case ParticleEffect::Fire:  m_particles.SpawnFire(p, d, scale, count); break;
            case ParticleEffect::Steam: m_particles.SpawnSteam(p, d, scale, count); break;
        }
    }

    void ProcessImGuiEvent(void* nativeEvent) override {
        ::ProcessImGuiEvent(nativeEvent);
    }

    void SetCamera(const float view[16], const float proj[16], const float pos[3]) override {
        memcpy(glm::value_ptr(m_view), view, sizeof(float) * 16);
        memcpy(glm::value_ptr(m_proj), proj, sizeof(float) * 16);
        m_mvp = m_proj * m_view; // 👈 算好 MVP
        m_camPos = glm::vec3(pos[0], pos[1], pos[2]);
    }

    void SubmitEntities(const GameRenderBoxPOD* boxes, uint32_t count) override {
        m_renderBoxes.assign(boxes, boxes + count);
        //printf("[Renderer] Received %u boxes. Box[0] Pos: %.1f, %.1f, %.1f\n", 
        //       count, m_renderBoxes[0].center[0], m_renderBoxes[0].center[1], m_renderBoxes[0].center[2]);
    }

    void SubmitDebugLines(const DebugLine* lines, uint32_t count) override {
        m_debugLines.assign(lines, lines + count);
    }

    void SetGameRoot(const char* root) override {
        if (root) {
            m_gameRoot = root;
            SetTextureCacheRoot(root); // 👈 这个函数我们之前提过，要确保它存在
        }
    }

    void SetPlayerHealth(float health) override { m_playerHealth = health; }

    void SetConsole(IConsole* console) override { m_console = console; }

    void SetSkybox(const char* skyName) override {
        if (!skyName || !skyName[0]) return;
        if (m_skyName == skyName) return;
        m_skyName = skyName;

        const char* faces[6] = { "rt", "lf", "ft", "bk", "up", "dn" };
        std::vector<std::string> paths;
        paths.reserve(6);
        for (int i = 0; i < 6; ++i) {
            paths.push_back(std::string("skybox/") + m_skyName + faces[i] + ".png");
        }
        m_skyboxTex = TextureCache::GetCubemap(paths);
        printf("[Skybox] '%s' -> tex=%u\n", m_skyName.c_str(), m_skyboxTex);
    }

    void SubmitDynamicLights(const DynamicLightPOD* lights, uint32_t count) override {
        if (lights && count > 0) {
            m_dynamicLights.assign(lights, lights + count);
        } else {
            m_dynamicLights.clear();
        }
    }

private:
    void CompileShaders() {
        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &Shaders::game_common_vert, NULL);
        glCompileShader(vs);

        // 👇 检查顶点着色器错误
        GLint success;
        char infoLog[1024];
        glGetShaderiv(vs, GL_COMPILE_STATUS, &success);
        if (!success) {
            glGetShaderInfoLog(vs, 1024, NULL, infoLog);
            std::cerr << "[Renderer] Vertex Shader Compile Error:\n" << infoLog << "\n";
        }

        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &Shaders::game_map_frag, NULL);
        glCompileShader(fs);

        // 👇 检查片元着色器错误
        glGetShaderiv(fs, GL_COMPILE_STATUS, &success);
        if (!success) {
            glGetShaderInfoLog(fs, 1024, NULL, infoLog);
            std::cerr << "[Renderer] Fragment Shader Compile Error:\n" << infoLog << "\n";
        }

        m_shaderProgram = glCreateProgram();
        glAttachShader(m_shaderProgram, vs);
        glAttachShader(m_shaderProgram, fs);
        glLinkProgram(m_shaderProgram);
        
        // 👇 检查链接错误
        glGetProgramiv(m_shaderProgram, GL_LINK_STATUS, &success);
        if (!success) {
            glGetProgramInfoLog(m_shaderProgram, 1024, NULL, infoLog);
            std::cerr << "[Renderer] Shader Link Error:\n" << infoLog << "\n";
        }

        glDeleteShader(vs);
        glDeleteShader(fs);
    }

    // 专门编译实体的着色器
    void CompileEntityShader() {
        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &Shaders::entity_solid_vert, NULL);
        glCompileShader(vs);

        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &Shaders::entity_solid_frag, NULL);
        glCompileShader(fs);

        m_cubeShader = glCreateProgram();
        glAttachShader(m_cubeShader, vs);
        glAttachShader(m_cubeShader, fs);
        glLinkProgram(m_cubeShader);

        GLint success;
        glGetProgramiv(m_cubeShader, GL_LINK_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetProgramInfoLog(m_cubeShader, 512, NULL, infoLog);
            std::cerr << "[Renderer] Entity Shader Link Error:\n" << infoLog << "\n";
        }

        glDeleteShader(vs);
        glDeleteShader(fs);
    }

    void InitEntityRenderResources() {
        // ==========================================
        // 1. 生成用于渲染实体的 Cube VAO/VBO
        // ==========================================
        float cubeVerts[] = {
            // 六个面，每个面两个三角形，共 36 个顶点
            -0.5f, -0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f,  0.5f, -0.5f,
             0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f, -0.5f, -0.5f, -0.5f,
            -0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0.5f,  0.5f,
             0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f, -0.5f, -0.5f,  0.5f,
            -0.5f,  0.5f,  0.5f, -0.5f,  0.5f, -0.5f, -0.5f, -0.5f, -0.5f,
            -0.5f, -0.5f, -0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f,
             0.5f,  0.5f,  0.5f,  0.5f,  0.5f, -0.5f,  0.5f, -0.5f, -0.5f,
             0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0.5f,  0.5f,
            -0.5f, -0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,
             0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f, -0.5f, -0.5f,
            -0.5f,  0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0.5f,
             0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f, -0.5f
        };
        glGenVertexArrays(1, &m_cubeVAO);
        glGenBuffers(1, &m_cubeVBO);
        glBindVertexArray(m_cubeVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_cubeVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVerts), cubeVerts, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

        // ==========================================
        // 2. 编译实体纯色 Shader
        // ==========================================
        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &Shaders::entity_solid_vert, NULL);
        glCompileShader(vs);

        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &Shaders::entity_solid_frag, NULL);
        glCompileShader(fs);

        m_cubeShader = glCreateProgram();
        glAttachShader(m_cubeShader, vs);
        glAttachShader(m_cubeShader, fs);
        glLinkProgram(m_cubeShader);

        GLint success;
        glGetProgramiv(m_cubeShader, GL_LINK_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetProgramInfoLog(m_cubeShader, 512, NULL, infoLog);
            std::cerr << "[Renderer] Entity Shader Link Error:\n" << infoLog << "\n";
        }

        glDeleteShader(vs);
        glDeleteShader(fs);
    }

    bool WorldToScreen(const float world[3], const glm::mat4& view, const glm::mat4& proj,
                            int width, int height, ImVec2& out) {
        glm::vec4 clip = proj * view * glm::vec4(world[0], world[1], world[2], 1.0f);
        if (clip.w <= 0.0f) return false;
        glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (ndc.z < -1.0f || ndc.z > 1.0f) return false;
        out.x = (ndc.x * 0.5f + 0.5f) * width;
        out.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * height;
        return true;
    }

    struct MaterialGroup {
        uint32_t indexOffset;
        uint32_t indexCount;
        GLuint textureId; // 未来接入真正的贴图
    };
    std::vector<MaterialGroup> m_materialGroups;

    SDL_GLContext m_glContext = nullptr;
    int m_width = 0;
    int m_height = 0;

    GLuint m_shaderProgram = 0;
    GLuint m_mapVAO = 0, m_mapVBO = 0, m_mapEBO = 0;
    GLuint m_mapIndexCount = 0;
    bool m_hasMap = false;
    
    glm::mat4 m_view;
    glm::mat4 m_proj;
    glm::mat4 m_mvp;
    glm::vec3 m_camPos;

    GLuint m_whiteTex = 0;
    std::string m_gameRoot;

    std::vector<GameRenderBoxPOD> m_renderBoxes;
    GLuint m_cubeVAO = 0, m_cubeVBO = 0, m_cubeShader = 0;

    GLuint m_staticModelProgram = 0;
    GLuint m_modelProgram = 0;
    GLuint m_weaponProgram = 0;
    std::unordered_map<std::string, std::vector<Mesh>> m_staticModels; 
    std::unordered_map<std::string, AnimatedModel> m_animatedModels;
    
    GameRenderSnapshotPOD m_weaponSnapshot;

    float m_playerHealth = 100.0f;

    IConsole* m_console = nullptr;

    std::vector<DebugLine> m_debugLines;

    ParticleSystem m_particles;

    std::vector<DynamicLightPOD> m_dynamicLights;

    GLuint m_skyboxTex = 0;
    GLuint m_skyboxVAO = 0, m_skyboxVBO = 0;
    GLuint m_skyboxProgram = 0;
    std::string m_skyName;    

    struct OwnedStaticModelItem {
        std::string modelPath;
        glm::mat4   model;
    };
    std::vector<OwnedStaticModelItem> m_staticPropDrawList;

    void UploadLightingUniforms(GLuint program) {
        glm::vec3 sunDir   = glm::normalize(glm::vec3(-0.3f, -1.0f, -0.5f));
        glm::vec3 sunColor = glm::vec3(0.55f, 0.65f, 0.85f);
        glm::vec3 ambient  = glm::vec3(0.18f, 0.20f, 0.25f);
        glUniform3fv(glGetUniformLocation(program, "uSunDir"),   1, &sunDir[0]);
        glUniform3fv(glGetUniformLocation(program, "uSunColor"), 1, &sunColor[0]);
        glUniform3fv(glGetUniformLocation(program, "uAmbient"),  1, &ambient[0]);
        glUniform3fv(glGetUniformLocation(program, "uCameraPos"),1, &m_camPos[0]);

        int dynCount = (int)std::min<size_t>(m_dynamicLights.size(), 8);
        glUniform1i(glGetUniformLocation(program, "uDynLightCount"), dynCount);

        float posArr[8 * 3]   = {};
        float colArr[8 * 3]   = {};
        float dirArr[8 * 3]   = {};
        float radArr[8]       = {};
        float intenArr[8]     = {};
        float innerCosArr[8]  = {};
        float outerCosArr[8]  = {};

        for (int i = 0; i < dynCount; ++i) {
            posArr[i * 3 + 0] = m_dynamicLights[i].pos[0];
            posArr[i * 3 + 1] = m_dynamicLights[i].pos[1];
            posArr[i * 3 + 2] = m_dynamicLights[i].pos[2];
            colArr[i * 3 + 0] = m_dynamicLights[i].color[0];
            colArr[i * 3 + 1] = m_dynamicLights[i].color[1];
            colArr[i * 3 + 2] = m_dynamicLights[i].color[2];
            dirArr[i * 3 + 0] = m_dynamicLights[i].dir[0];
            dirArr[i * 3 + 1] = m_dynamicLights[i].dir[1];
            dirArr[i * 3 + 2] = m_dynamicLights[i].dir[2];
            radArr[i]         = m_dynamicLights[i].radius;
            intenArr[i]       = m_dynamicLights[i].intensity;
            innerCosArr[i]    = m_dynamicLights[i].innerCos;
            outerCosArr[i]    = m_dynamicLights[i].outerCos;
        }

        glUniform3fv(glGetUniformLocation(program, "uDynLightPos[0]"), 8, posArr);
        glUniform3fv(glGetUniformLocation(program, "uDynLightColor[0]"), 8, colArr);
        glUniform3fv(glGetUniformLocation(program, "uDynLightDir[0]"), 8, dirArr);
        glUniform1fv(glGetUniformLocation(program, "uDynLightRadius[0]"), 8, radArr);
        glUniform1fv(glGetUniformLocation(program, "uDynLightIntensity[0]"), 8, intenArr);
        glUniform1fv(glGetUniformLocation(program, "uDynLightInnerCos[0]"), 8, innerCosArr);
        glUniform1fv(glGetUniformLocation(program, "uDynLightOuterCos[0]"), 8, outerCosArr);
    }

    AnimatedModel& GetOrLoadAnimatedModel(const std::string& relPath) {
        auto it = m_animatedModels.find(relPath);
        if (it != m_animatedModels.end()) {
            return it->second;
        }

        AnimatedModel animModel;
        std::string fullPath = m_gameRoot + relPath;
        LoadedModelData data = ModelLoader::LoadModel(fullPath, animModel.boneMap, animModel.boneCounter, animModel.anims);
        animModel.meshes = std::move(data.meshes);
        animModel.scene = data.scene;

        // 1. 自动加载同名 *_animations.gltf (如 models/monk.gltf -> models/monk_animations.gltf)
        namespace fs = std::filesystem;
        fs::path p(fullPath);
        fs::path siblingAnim = p.parent_path() / (p.stem().string() + "_animations" + p.extension().string());
        if (fs::exists(siblingAnim)) {
            ModelLoader::LoadAnimations(siblingAnim.string(), animModel.anims);
        }

        // 2. 如果是 ValveBiped 人类骨骼，自动挂载通用共享动画包 (若存在)
        if (animModel.boneMap.count("ValveBiped.Bip01_Pelvis") > 0) {
            const char* sharedAnims[] = {
                "models/humans/male_shared.gltf",
                "models/humans/male_ss.gltf",
                "models/humans/male_gestures.gltf"
            };
            for (const char* relShared : sharedAnims) {
                fs::path sharedPath = fs::path(m_gameRoot) / relShared;
                if (fs::exists(sharedPath) && sharedPath != p) {
                    ModelLoader::LoadAnimations(sharedPath.string(), animModel.anims);
                }
            }
        }

        return m_animatedModels.emplace(relPath, std::move(animModel)).first->second;
    }


};

extern "C" RETRO_API IRenderer* CreateRenderer() { return new RendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer* p) { delete p; }