// renderer_metal/MetalRenderer.mm
#include "IRenderer.h"
#include "IConsole.h"
#include "RetroAPI.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_metal.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <iostream>
#include <string>

class MetalRendererImpl : public IRenderer {
public:
    bool Init(void* sdlWindow) override {
        m_window = static_cast<SDL_Window*>(sdlWindow);
        if (!m_window) return false;

        m_metalView = SDL_Metal_CreateView(m_window);
        if (!m_metalView) {
            std::cerr << "[MetalRenderer] SDL_Metal_CreateView failed: " << SDL_GetError() << "\n";
            return false;
        }

        m_device = MTLCreateSystemDefaultDevice();
        if (!m_device) {
            std::cerr << "[MetalRenderer] MTLCreateSystemDefaultDevice failed.\n";
            return false;
        }

        m_layer = (__bridge CAMetalLayer*)SDL_Metal_GetLayer(m_metalView);
        m_layer.device = m_device;
        m_layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        m_layer.framebufferOnly = YES;

        m_commandQueue = [m_device newCommandQueue];
        if (!m_commandQueue) return false;

        std::cout << "[MetalRenderer] Initialized skeleton ("
                  << [[m_device name] UTF8String] << ").\n";
        return true;
    }

    void Shutdown() override {
        m_currentDrawable = nil;
        m_currentCmdBuf = nil;
        m_commandQueue = nil;
        m_device = nil;
        m_layer = nil;
        if (m_metalView) {
            SDL_Metal_DestroyView(m_metalView);
            m_metalView = nullptr;
        }
    }

    void SetGameRoot(const char* gameRoot) override { m_gameRoot = gameRoot ? gameRoot : ""; }
    void SetConsole(IConsole* console) override { m_console = console; }
    void SetSkybox(const char* skyName) override {}
    void SetCamera(const float[16], const float[16], const float[3]) override {}
    void SubmitMap(const float*, uint32_t, const uint32_t*, uint32_t, const MapMaterialGroupPOD*, uint32_t) override {}
    void SubmitEntities(const GameRenderBoxPOD*, uint32_t) override {}
    void SubmitDebugLines(const DebugLine*, uint32_t) override {}
    void SubmitStaticModels(const StaticModelDrawItem*, uint32_t) override {}
    void SubmitGameSnapshot(const GameRenderSnapshotPOD*) override {}
    void ProcessImGuiEvent(void*) override {}
    void SetPlayerHealth(float) override {}
    void SubmitImGui(void*) override {}
    void SpawnSpark(const float[3], int) override {}
    void UpdateParticles(float) override {}
    void SpawnParticleEffect(ParticleEffect type, const float pos[3],
                            const float dir[3], float scale, int count) override {}

    void BeginFrame(int width, int height) override {
        if (width <= 0 || height <= 0 || !m_layer) return;

        int dw = width, dh = height;
        SDL_Metal_GetDrawableSize(m_window, &dw, &dh);
        m_layer.drawableSize = CGSizeMake(dw, dh);

        @autoreleasepool {
            m_currentDrawable = [m_layer nextDrawable];
            if (!m_currentDrawable) return;

            MTLRenderPassDescriptor* rpd = [MTLRenderPassDescriptor renderPassDescriptor];
            rpd.colorAttachments[0].texture = m_currentDrawable.texture;
            rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
            rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
            rpd.colorAttachments[0].clearColor = MTLClearColorMake(0.45, 0.62, 0.82, 1.0);

            m_currentCmdBuf = [m_commandQueue commandBuffer];
            id<MTLRenderCommandEncoder> enc = [m_currentCmdBuf renderCommandEncoderWithDescriptor:rpd];
            [enc endEncoding];
        }
    }

    void EndFrame() override {
        @autoreleasepool {
            if (m_currentCmdBuf && m_currentDrawable) {
                [m_currentCmdBuf presentDrawable:m_currentDrawable];
                [m_currentCmdBuf commit];
            }
            m_currentDrawable = nil;
            m_currentCmdBuf = nil;
        }
    }

    void SubmitDynamicLights(const DynamicLightPOD* lights, uint32_t count) override {

    }

    void SetGlobalLight(const float sunDir[3], const float sunColor[3], const float ambient[3]) override {
    }    

private:
    SDL_Window*         m_window          = nullptr;
    SDL_MetalView       m_metalView       = nullptr;
    CAMetalLayer*       m_layer           = nil;
    id<MTLDevice>       m_device          = nil;
    id<MTLCommandQueue> m_commandQueue    = nil;
    id<CAMetalDrawable> m_currentDrawable = nil;
    id<MTLCommandBuffer> m_currentCmdBuf  = nil;
    std::string         m_gameRoot;
    IConsole*           m_console         = nullptr;
};

extern "C" RETRO_API IRenderer* CreateRenderer() { return new MetalRendererImpl(); }
extern "C" RETRO_API void DestroyRenderer(IRenderer* p) { delete p; }
