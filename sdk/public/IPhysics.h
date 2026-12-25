#pragma once
#include <cstdint>

struct RaycastResult {
    bool     hit      = false;
    float    distance = 0.0f;
    float    point[3] = {};
    float    normal[3] = {};
    uint32_t bodyId   = 0;       // 0 = 无效 / 静态世界
    void*    userData = nullptr; // Entity*，由 libbase 注入
};

class IPhysics {
public:
    virtual ~IPhysics() = default;

    virtual bool Init() = 0;
    virtual void Shutdown() = 0;
    virtual void Step(float dt) = 0;

    // layerMask: 位掩码，bit0=NON_MOVING, bit1=MOVING, bit2=DEBRIS...
    // ignoreBodyId: 0 表示不忽略
    virtual bool Raycast(const float origin[3], const float dir[3],
                         float maxDist, uint32_t layerMask,
                         uint32_t ignoreBodyId, RaycastResult* out) = 0;

    // 创建动态盒体，返回 bodyId（内部是 JPH::BodyID.GetIndexAndSequenceNumber()）
    virtual uint32_t CreateBox(const float halfExtents[3],
                               const float center[3],
                               float mass, uint32_t layer,
                               void* userData) = 0;

    virtual int CreateCharacter(float x, float y, float z) = 0;
    virtual void UpdateCharacter(int charId, const float vel[3], float dt, bool* outGrounded, float* outPos) = 0;
    virtual void DestroyCharacter(int charId) = 0;
    virtual void DestroyBody(uint32_t bodyId) = 0;
    virtual void* GetUserData(uint32_t bodyId) = 0;

    // 速度/位置
    virtual void SetBodyVelocity(uint32_t bodyId, float vx, float vy, float vz) = 0;
    virtual void SetBodyGravityFactor(uint32_t bodyId, float factor) = 0;
    virtual bool GetBodyPosition(uint32_t bodyId, float* x, float* y, float* z) = 0;

    virtual bool CreateStaticMesh(const float* verts, uint32_t nv,
                                const uint32_t* indices, uint32_t ni) = 0;

    virtual bool  TraceStaticMesh(const float origin[3], const float dir[3],
                                float maxDist, float* outNormal, float* outDist) = 0;
    virtual void  SetBodyPosition(uint32_t bodyId, float x, float y, float z) = 0; 
    
    virtual uint32_t CreateTrapBody(const float center[3], const float halfExtents[3], void* userData) = 0;                                 

    // 新增：切换 body 是否参与碰撞（不销毁 body，保位置/形状）
    // active=true  → 加入 broadphase，参与碰撞与射线
    // active=false → 移出 broadphase，穿透/不阻挡
    virtual void SetBodySolid(uint32_t bodyId, bool active) = 0;

    virtual uint32_t CreateStaticBox(const float halfExtents[3],
                                    const float center[3],
                                    void* userData) = 0;    
};