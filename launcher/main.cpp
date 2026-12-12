#include <iostream>
#include "EngineContext.h"
#include "IPlatform.h"
#include "IRenderer.h"

// 声明 DLL 导出的工厂函数
extern "C" {
#ifdef _WIN32
    __declspec(dllimport) IPlatform* CreatePlatform();
    __declspec(dllimport) void DestroyPlatform(IPlatform* p);
    __declspec(dllimport) IRenderer* CreateRenderer();
    __declspec(dllimport) void DestroyRenderer(IRenderer* p);
#else
    IPlatform* CreatePlatform();
    void DestroyPlatform(IPlatform* p);
    IRenderer* CreateRenderer();
    void DestroyRenderer(IRenderer* p);
#endif
}

int main(int argc, char* argv[]) {
    std::cout << "=== Retro Engine Launcher ===\n";

    // 1. 拉起 Platform (SDL 窗口)
    IPlatform* platform = CreatePlatform();
    if (!platform->Init("Retro Engine", 1280, 720)) {
        std::cerr << "Failed to init platform\n";
        return 1;
    }

    // 2. 拉起 Renderer (OpenGL 上下文 + ImGui 初始化)
    IRenderer* renderer = CreateRenderer();
    if (!renderer->Init(platform->GetNativeWindow())) {
        std::cerr << "Failed to init renderer\n";
        return 1;
    }

    bool running = true;
    PlatformEvent e;
    
    // 3. 主循环
    while (running) {
        while (platform->PollEvent(&e)) {
            if (e.type == PlatformEvent::Quit) {
                running = false;
            }
            // 把原生事件转发给 Renderer，这样 ImGui 才能收到鼠标键盘
            renderer->ProcessImGuiEvent(platform->GetNativeEvent());
        }

        int w, h;
        platform->GetWindowSize(&w, &h);

        // 渲染一帧
        renderer->BeginFrame(w, h);
        
        // 这里以后会插 hl2game 的 Update 和 Render
        // game->Update(dt); game->Render();

        renderer->EndFrame();
        platform->SwapBuffers();
    }

    // 4. 清理
    renderer->Shutdown();
    DestroyRenderer(renderer);
    platform->Shutdown();
    DestroyPlatform(platform);

    return 0;
}