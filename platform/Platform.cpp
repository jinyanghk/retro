// platform/Platform.cpp
#include "IPlatform.h"
#include "RetroAPI.h"
#ifdef _MSC_VER
#include "SDL.h"
#else
#include <SDL2/SDL.h>
#endif
#include <iostream>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

class PlatformImpl : public IPlatform {
public:
    bool Init(const char* title, int width, int height,
              GraphicsAPI api = GraphicsAPI::OpenGL,
              WindowMode windowMode = WindowMode::Windowed) override {
#ifdef _WIN32
        ::SetProcessDPIAware();
#endif
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cerr << "[Platform] SDL_Init failed: " << SDL_GetError() << "\n";
            return false;
        }

        m_api = api;
        Uint32 windowFlags = SDL_WINDOW_ALLOW_HIGHDPI;

        if (windowMode == WindowMode::Fullscreen) {
            windowFlags |= SDL_WINDOW_FULLSCREEN;
        } else if (windowMode == WindowMode::Borderless) {
            windowFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_BORDERLESS;
        } else {
            windowFlags |= SDL_WINDOW_RESIZABLE;
        }

        if (m_api == GraphicsAPI::OpenGL) {
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
            SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
            windowFlags |= SDL_WINDOW_OPENGL;
        } else if (m_api == GraphicsAPI::Vulkan) {
            windowFlags |= SDL_WINDOW_VULKAN;
        } else if (api == GraphicsAPI::Metal) {
            windowFlags |= SDL_WINDOW_METAL;
        }

        m_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                    width, height, windowFlags);
        if (!m_window) {
            std::cerr << "[Platform] SDL_CreateWindow failed: " << SDL_GetError() << "\n";
            SDL_Quit();
            return false;
        }

        SDL_GetWindowSize(m_window, &m_width, &m_height);
        m_mainThreadId = std::this_thread::get_id();
        return true;
    }

    void Shutdown() override {
        if (m_window) {
            SDL_DestroyWindow(m_window);
            m_window = nullptr;
        }
        SDL_Quit();
    }

    bool PollEvent(PlatformEvent* out) override {
        if (!out) return false;
        while (SDL_PollEvent(&m_currentEvent)) {
            switch (m_currentEvent.type) {
                case SDL_QUIT:
                    out->type = PlatformEvent::Quit;
                    return true;
                case SDL_KEYDOWN:
                    out->type = PlatformEvent::KeyDown;
                    out->key = m_currentEvent.key.keysym.scancode;
                    out->down = true;
                    return true;
                case SDL_KEYUP:
                    out->type = PlatformEvent::KeyUp;
                    out->key = m_currentEvent.key.keysym.scancode;
                    out->down = false;
                    return true;
                case SDL_MOUSEMOTION:
                    out->type = PlatformEvent::MouseMove;
                    out->x = m_currentEvent.motion.x;
                    out->y = m_currentEvent.motion.y;
                    out->xrel = m_currentEvent.motion.xrel;
                    out->yrel = m_currentEvent.motion.yrel;
                    m_mouseDeltaX += static_cast<float>(out->xrel);
                    m_mouseDeltaY += static_cast<float>(out->yrel);
                    return true;
                case SDL_MOUSEBUTTONDOWN:
                    out->type = PlatformEvent::MouseButtonDown;
                    out->button = m_currentEvent.button.button;
                    out->down = true;
                    return true;
                case SDL_MOUSEBUTTONUP:
                    out->type = PlatformEvent::MouseButtonUp;
                    out->button = m_currentEvent.button.button;
                    out->down = false;
                    return true;
                case SDL_MOUSEWHEEL:
                    out->type = PlatformEvent::MouseWheel;
                    out->wheel = m_currentEvent.wheel.preciseY;
                    return true;
                case SDL_WINDOWEVENT:
                    if (m_currentEvent.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                        out->type = PlatformEvent::WindowResize;
                        out->x = m_currentEvent.window.data1;
                        out->y = m_currentEvent.window.data2;
                        m_width = out->x;
                        m_height = out->y;
                        return true;
                    }
                    break;
                default:
                    break;
            }
        }
        return false;
    }

    bool IsMainThread() const override {
        return std::this_thread::get_id() == m_mainThreadId;
    }

    void* GetNativeWindow() const override {
        return m_window;
    }

    bool IsKeyDown(uint32_t scancode) const override {
        const Uint8* state = SDL_GetKeyboardState(nullptr);
        if (scancode < SDL_NUM_SCANCODES) {
            return state[scancode] != 0;
        }
        return false;
    }

    void GetMouseDelta(float* dx, float* dy) override {
        if (dx) *dx = m_mouseDeltaX;
        if (dy) *dy = m_mouseDeltaY;
        m_mouseDeltaX = 0.0f;
        m_mouseDeltaY = 0.0f;
    }

    void SetRelativeMouse(bool enabled) override {
        SDL_SetRelativeMouseMode(enabled ? SDL_TRUE : SDL_FALSE);
    }

    void GetWindowSize(int* w, int* h) const override {
        if (w) *w = m_width;
        if (h) *h = m_height;
    }

    void SwapBuffers() override {
        if (m_window && m_api == GraphicsAPI::OpenGL) {
            SDL_GL_SwapWindow(m_window);
        }
    }

    void* GetNativeEvent() override {
        return &m_currentEvent;
    }

    bool IsMouseButtonDown(uint32_t button) const override {
        Uint32 mask = SDL_GetMouseState(nullptr, nullptr);
        return (mask & SDL_BUTTON(button)) != 0;
    }

private:
    GraphicsAPI     m_api = GraphicsAPI::OpenGL;
    SDL_Window*     m_window = nullptr;
    int             m_width = 0;
    int             m_height = 0;
    std::thread::id m_mainThreadId;
    SDL_Event       m_currentEvent{};
    float           m_mouseDeltaX = 0.0f;
    float           m_mouseDeltaY = 0.0f;
};

extern "C" RETRO_API IPlatform* CreatePlatform() { return new PlatformImpl(); }
extern "C" RETRO_API void DestroyPlatform(IPlatform* p) { delete p; }
