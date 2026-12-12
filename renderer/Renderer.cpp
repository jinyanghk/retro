#include "IRenderer.h"
#include "RetroAPI.h"
#include <iostream>
#include <GL/glew.h>
#ifdef _MSC_VER
#include "SDL.h"
#else
#include <SDL2/SDL.h>
#endif
// ImGui 核心与后端
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"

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
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);

        // 初始化 ImGui
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGui::StyleColorsDark();
        ImGui_ImplSDL2_InitForOpenGL(window, m_glContext);
        ImGui_ImplOpenGL3_Init("#version 330");

        std::cout << "[Renderer] Initialized OpenGL " << glGetString(GL_VERSION) << "\n";
        return true;
    }

    void Shutdown() override {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        SDL_GL_DeleteContext(m_glContext);
    }

    void BeginFrame(int width, int height) override {
        m_width = width;
        m_height = height;
        glViewport(0, 0, width, height);
        glClearColor(0.1f, 0.1f, 0.15f, 1.0f); // 偏蓝的深色
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // ImGui 帧开始
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // 👇 临时测试 UI，验证 ImGui 是否工作
        ImGui::Begin("Debug Window");
        ImGui::Text("Hello from librenderer.dll!");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::End();
    }

    void SetCamera(const float view[16], const float proj[16]) override {
        // 保存起来，以后给 SubmitXXX 用
    }

    void SubmitMap(const MapDrawItem* items, uint32_t count) override {
        // 暂时什么都不画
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
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    void SpawnSpark(const float pos[3], int count) override {}
    void UpdateParticles(float dt) override {}
    void ProcessImGuiEvent(void* nativeEvent) override {
        // 处理 SDL 事件给 ImGui
        // 在这里我们暂时不处理，等 launcher 真正把事件传过来
    }

private:
    SDL_GLContext m_glContext = nullptr;
    int m_width = 0;
    int m_height = 0;
};

extern "C" RETRO_API IRenderer* CreateRenderer() { return new RendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer* p) { delete p; }