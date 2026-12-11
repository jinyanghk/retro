#pragma once
#include <cstdint>

// 地图绘制项（POD）
struct MapDrawItem {
    const float*    vertexData  = nullptr;  // interleaved，stride 由 material 决定
    uint32_t        vertexCount = 0;
    const uint32_t* indexData   = nullptr;
    uint32_t        indexCount  = 0;
    uint32_t        materialId  = 0;
    float           model[16]   = {};       // column-major
};

// 静态模型绘制项（POD）
struct StaticModelDrawItem {
    const char* modelPath = nullptr;  // 生命周期由调用方保证
    float       model[16] = {};
};

// 游戏渲染快照（POD，由 libbase 填充，librenderer 消费）
struct GameRenderBoxPOD {
    float center[3]     = {};
    float halfExtents[3] = {};
    float color[3]      = {1.0f, 1.0f, 1.0f};
    float yaw           = 0.0f;
    int   entityType    = 0;   // 0=physbox 1=door 2=barrel 3=zombie
    int   animState     = 0;
    char  modelName[256] = {};
};

struct GameRenderSnapshotPOD {
    const GameRenderBoxPOD* boxes = nullptr;
    int boxCount = 0;

    int   activeWeapon = 0;
    float weaponOffset[3]   = {};
    float weaponRotation[3] = {};
    float weaponScale[3]    = {1.0f, 1.0f, 1.0f};
    char  weaponModelPath[256] = {};
    char  weaponFireSound[256] = {};
    char  weaponReloadSound[256] = {};
    int   weaponAnimState = 0;

    bool  holdingObject = false;
    float heldCenter[3] = {};

    float recoilTimer      = 0.0f;
    float recoilDuration   = 0.25f;
    float crosshairHitTimer = 0.0f;
};

class IRenderer {
public:
    virtual ~IRenderer() = default;

    // nativeWindow 是 IPlatform::GetNativeWindow() 返回的 void*
    virtual bool Init(void* nativeWindow) = 0;
    virtual void Shutdown() = 0;

    virtual void BeginFrame(int width, int height) = 0;

    // 相机
    virtual void SetCamera(const float view[16], const float proj[16]) = 0;

    // 提交
    virtual void SubmitMap(const MapDrawItem* items, uint32_t count) = 0;
    virtual void SubmitStaticModels(const StaticModelDrawItem* items, uint32_t count) = 0;
    virtual void SubmitGameSnapshot(const GameRenderSnapshotPOD* snap) = 0;

    // ImGui：libengine 构建 ImDrawData，librenderer 画
    virtual void SubmitImGui(void* imDrawData) = 0;

    virtual void EndFrame() = 0;

    // 粒子系统（librenderer 内部）
    virtual void SpawnSpark(const float pos[3], int count) = 0;
    virtual void UpdateParticles(float dt) = 0;

    // 内部转 SDL_Event*
    virtual void ProcessImGuiEvent(void* nativeEvent) = 0;  
};