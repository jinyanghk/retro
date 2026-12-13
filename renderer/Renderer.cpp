#include "IRenderer.h"
#include "RetroAPI.h"
#include "TextureCache.h"

#include <iostream>
#include <vector>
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

static float main_scale = 1.0f;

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
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGui::StyleColorsDark();
        main_scale = ImGui_ImplSDL2_GetContentScaleForDisplay(0);
        ImGuiStyle& style = ImGui::GetStyle();
        style.ScaleAllSizes(main_scale);
        style.FontScaleDpi = main_scale;  
        ImGui_ImplSDL2_InitForOpenGL(window, m_glContext);
        ImGui_ImplOpenGL3_Init("#version 330");

        // 初始化实体渲染资源（Cube 和 Shader）
        InitEntityRenderResources();

        std::cout << "[Renderer] Initialized OpenGL " << glGetString(GL_VERSION) << "\n";
        return true;
    }

    void Shutdown() override {
        if (m_mapVAO) glDeleteVertexArrays(1, &m_mapVAO);
        if (m_mapVBO) glDeleteBuffers(1, &m_mapVBO);
        if (m_mapEBO) glDeleteBuffers(1, &m_mapEBO);
        if (m_shaderProgram) glDeleteProgram(m_shaderProgram);

        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        SDL_GL_DeleteContext(m_glContext);
    }

    void BeginFrame(int width, int height) override {
        m_width = width;
        m_height = height;
        glViewport(0, 0, width, height);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        
        ImGui::Begin("Debug Window");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Camera Pos: %.1f, %.1f, %.1f", m_camPos.x, m_camPos.y, m_camPos.z);
        if (m_hasMap) ImGui::Text("Map Indices: %u", m_mapIndexCount);
        ImGui::End();
    }

    void SubmitMap(const float* verts, uint32_t nv, 
                   const uint32_t* indices, uint32_t ni,
                   const MapMaterialGroupPOD* groups, uint32_t groupCount) override {
        if (m_hasMap) return;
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

        // 保存材质组
        for (uint32_t i = 0; i < groupCount; ++i) {
            MaterialGroup g;
            g.indexOffset = groups[i].indexOffset;
            g.indexCount = groups[i].indexCount;
            // 👇 直接从真实缓存里拿贴图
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
        // 暂时什么都不画
    }

    void SubmitGameSnapshot(const GameRenderSnapshotPOD* snap) override {
        // 暂时什么都不画
    }

    void SubmitImGui(void* imDrawData) override {
        // 暂时由 Renderer 内部管理 ImGui，所以不在这里画
    }

    void EndFrame() override {
        if (m_hasMap) {
            glUseProgram(m_shaderProgram);
            GLint mvpLoc = glGetUniformLocation(m_shaderProgram, "uMVP");
            glUniformMatrix4fv(mvpLoc, 1, GL_FALSE, glm::value_ptr(m_mvp));
            glm::mat4 model = glm::mat4(1.0f);
            glUniformMatrix4fv(glGetUniformLocation(m_shaderProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(model));

            // 设置贴图槽位
            glUniform1i(glGetUniformLocation(m_shaderProgram, "uTex"), 0);
            glActiveTexture(GL_TEXTURE0);

            glBindVertexArray(m_mapVAO);
            
            // 👇 按材质组分批绘制
            for (const auto& g : m_materialGroups) {
                glBindTexture(GL_TEXTURE_2D, g.textureId);
                // 使用 offset 绘制部分索引
                glDrawElements(GL_TRIANGLES, g.indexCount, GL_UNSIGNED_INT, (void*)(g.indexOffset * sizeof(uint32_t)));
            }

            glBindVertexArray(0);
            glUseProgram(0);
        }

        // 渲染实体方块
        if (!m_renderBoxes.empty()) {
            glUseProgram(m_cubeShader);
            GLint mvpLoc = glGetUniformLocation(m_cubeShader, "uMVP");
            GLint colorLoc = glGetUniformLocation(m_cubeShader, "uColor");
            
            glBindVertexArray(m_cubeVAO);  // 👈 确保绑定了！
            for (const auto& box : m_renderBoxes) {
                glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(box.center[0], box.center[1], box.center[2]));
                model = glm::scale(model, glm::vec3(box.halfExtents[0], box.halfExtents[1], box.halfExtents[2]) * 2.0f);
                
                glUniformMatrix4fv(mvpLoc, 1, GL_FALSE, glm::value_ptr(m_mvp * model));
                glUniform3fv(colorLoc, 1, box.color);
                
                glDrawArrays(GL_TRIANGLES, 0, 36);
            }
            glBindVertexArray(0);  // 画完解绑
            glUseProgram(0);
            
            m_renderBoxes.clear();
        }  

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    void SpawnSpark(const float pos[3], int count) override {}
    void UpdateParticles(float dt) override {}
    void ProcessImGuiEvent(void* nativeEvent) override {
        // 处理 SDL 事件给 ImGui
        // 在这里我们暂时不处理，等 launcher 真正把事件传过来
    }

    void SetCamera(const float view[16], const float proj[16], const float pos[3]) override {
        memcpy(glm::value_ptr(m_view), view, sizeof(float) * 16);
        memcpy(glm::value_ptr(m_proj), proj, sizeof(float) * 16);
        m_mvp = m_proj * m_view; // 👈 算好 MVP
        m_camPos = glm::vec3(pos[0], pos[1], pos[2]);
    }

    void SubmitEntities(const GameRenderBoxPOD* boxes, uint32_t count) override {
        //printf("[Renderer] Received %u entity boxes\n", count); // 👈 加上这句
        m_renderBoxes.assign(boxes, boxes + count);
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

    std::vector<GameRenderBoxPOD> m_renderBoxes;
    GLuint m_cubeVAO = 0, m_cubeVBO = 0, m_cubeShader = 0;
};

extern "C" RETRO_API IRenderer* CreateRenderer() { return new RendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer* p) { delete p; }