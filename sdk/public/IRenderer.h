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
    float color[3]      = {1.0f, 1.0f, 1.0f}; // 用于方块渲染的颜色
    float yaw           = 0.0f;
    
    int   entityType     = 0;
    int   animState     = 0;
    char  animName[64] = {};   // 新增：当前动画名（空 = 用 animState 默认）
    char  modelName[256] = {}; // 预留：以后用来加载 3D 模型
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

// 地图材质组数据（POD）
struct MapMaterialGroupPOD {
    char name[64];
    uint32_t indexOffset;
    uint32_t indexCount;
};

// 通用的调试线段（世界坐标）
struct DebugLine {
    float a[3] = {};
    float b[3] = {};
    float color[3] = { 0.0f, 1.0f, 0.0f }; // 默认绿色
};

enum class ParticleEffect {
    Spark,      // 火花（向下/四散，短命）
    Fire,       // 火焰（上浮，橙→红→黑）
    Steam,      // 蒸汽（上浮，白色半透明）
};

struct DynamicLightPOD {
    float pos[3]      = {};
    float color[3]    = {1.0f, 1.0f, 1.0f};
    float radius      = 200.0f;
    float intensity   = 1.0f;
    float dir[3]      = {0.0f, -1.0f, 0.0f};
    float innerCos    = -2.0f; // <= -1.0 means omnidirectional point light
    float outerCos    = -2.0f;
};

class IConsole;

class IRenderer {
public:
    virtual ~IRenderer() = default;

    virtual bool Init(void* nativeWindow) = 0;
    virtual void Shutdown() = 0;

    virtual void BeginFrame(int width, int height) = 0;
    virtual void EndFrame() = 0;

    // 👇 改成三参数（把相机位置也传进去，方便以后做粒子或 3D 音效）
    virtual void SetCamera(const float view[16], const float proj[16], const float pos[3]) = 0;
    
    // 👇 替换掉之前的 SubmitMap
    virtual void SubmitMap(const float* verts, uint32_t nv, 
                           const uint32_t* indices, uint32_t ni,
                           const MapMaterialGroupPOD* groups, uint32_t groupCount) = 0;

    virtual void SubmitStaticModels(const StaticModelDrawItem* items, uint32_t count) = 0;
    virtual void SubmitGameSnapshot(const GameRenderSnapshotPOD* snap) = 0;
    virtual void SubmitImGui(void* imDrawData) = 0;

    virtual void SpawnSpark(const float pos[3], int count) = 0;
    virtual void UpdateParticles(float dt) = 0;
    virtual void ProcessImGuiEvent(void* nativeEvent) = 0;

    virtual void SubmitEntities(const GameRenderBoxPOD* boxes, uint32_t count) = 0;

    virtual void SetGameRoot(const char* root) = 0;

    virtual void SetPlayerHealth(float health) = 0;

    virtual void SetConsole(IConsole* console) = 0;

    virtual void SubmitDebugLines(const DebugLine* lines, uint32_t count) = 0;

    virtual void SpawnParticleEffect(ParticleEffect type, const float pos[3],
                                    const float dir[3], float scale, int count) = 0;    

    virtual void SubmitDynamicLights(const DynamicLightPOD* lights, uint32_t count) = 0;

    virtual void SetSkybox(const char* skyName) = 0;

    virtual void SetGlobalLight(const float sunDir[3], const float sunColor[3], const float ambient[3]) = 0;    
};