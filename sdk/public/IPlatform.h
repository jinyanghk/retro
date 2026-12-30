// sdk/public/IPlatform.h
#pragma once
#include <cstdint>

enum class GraphicsAPI {
    OpenGL,
    Vulkan,
    DirectX11,
    Metal
};

enum class WindowMode {
    Windowed = 0,
    Fullscreen,
    Borderless
};

// 平台无关的事件结构（POD）
struct PlatformEvent {
    enum Type : uint32_t {
        Quit = 0,
        KeyDown,
        KeyUp,
        MouseMove,
        MouseButtonDown,
        MouseButtonUp,
        WindowResize,
        MouseWheel
    } type = Quit;

    uint32_t key    = 0;     // SDL_Scancode 数值，不暴露 SDL 类型
    int32_t  x      = 0;     // 鼠标位置 / 窗口宽
    int32_t  y      = 0;     // 鼠标位置 / 窗口高
    int32_t  xrel   = 0;     // 鼠标相对移动
    int32_t  yrel   = 0;
    uint32_t button = 0;     // 0=左 1=右 2=中
    bool     down   = false;
    float    wheel  = 0.0f;
};

class IPlatform {
public:
    virtual ~IPlatform() = default;

    virtual bool Init(const char* title, int width, int height,
                      GraphicsAPI api = GraphicsAPI::OpenGL,
                      WindowMode windowMode = WindowMode::Windowed) = 0;
    virtual void Shutdown() = 0;

    // 返回 false 表示事件队列已空
    virtual bool PollEvent(PlatformEvent* out) = 0;

    // 主线程断言：SDL2 窗口与渲染 API 硬性要求
    virtual bool IsMainThread() const = 0;

    // 窗口句柄，给 librenderer 创建渲染上下文 / Surface 用（内部是 SDL_Window*）
    virtual void* GetNativeWindow() const = 0;

    // 输入状态
    virtual bool IsKeyDown(uint32_t scancode) const = 0;
    virtual void GetMouseDelta(float* dx, float* dy) = 0;
    virtual void SetRelativeMouse(bool enabled) = 0;

    // 窗口尺寸
    virtual void GetWindowSize(int* w, int* h) const = 0;

    // 交换缓冲（仅 OpenGL 模式调用 SDL_GL_SwapWindow；Vulkan 模式下为 no-op）
    virtual void SwapBuffers() = 0;

    // SDL_Event*，给 ImGui 后端用
    virtual void* GetNativeEvent() = 0;

    virtual bool IsMouseButtonDown(uint32_t button) const = 0;
};
