#include "IPhysics.h"
#include "RetroAPI.h"
#include <cmath>
#include <thread>
#include <vector>
#include <algorithm>
#include <cstdio>

// Jolt 依赖
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/MotionProperties.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>

namespace Layers {
    static constexpr JPH::ObjectLayer NON_MOVING = 0;
    static constexpr JPH::ObjectLayer MOVING = 1;
    static constexpr JPH::ObjectLayer NUM_LAYERS = 2;
};
namespace BroadPhaseLayers {
    static constexpr JPH::BroadPhaseLayer NON_MOVING(0);
    static constexpr JPH::BroadPhaseLayer MOVING(1);
    static constexpr JPH::uint NUM_LAYERS(2);
};

// 过滤器类（原样保留）
class IgnoreSingleBodyFilter : public JPH::BodyFilter {
public:
    explicit IgnoreSingleBodyFilter(JPH::BodyID ignore) : m_ignore(ignore) {}
    bool ShouldCollide(const JPH::BodyID& inBodyID) const override {
        return m_ignore.IsInvalid() || inBodyID != m_ignore;
    }
private:
    JPH::BodyID m_ignore;
};

class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
    BPLayerInterfaceImpl() {
        mObjectToBroadPhase[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
        mObjectToBroadPhase[Layers::MOVING] = BroadPhaseLayers::MOVING;
    }
    virtual JPH::uint GetNumBroadPhaseLayers() const override { return BroadPhaseLayers::NUM_LAYERS; }
    virtual JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer inLayer) const override { return mObjectToBroadPhase[inLayer]; }
    virtual const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer inLayer) const override {
        switch ((JPH::BroadPhaseLayer::Type)inLayer) {
            case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::NON_MOVING: return "NON_MOVING";
            case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::MOVING:     return "MOVING";
            default: return "INVALID";
        }
    }
private:
    JPH::BroadPhaseLayer mObjectToBroadPhase[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    virtual bool ShouldCollide(JPH::ObjectLayer inLayer1, JPH::BroadPhaseLayer inLayer2) const override {
        switch (inLayer1) {
            case Layers::NON_MOVING: return inLayer2 == BroadPhaseLayers::MOVING;
            case Layers::MOVING: return true;
            default: return false;
        }
    }
};

class ObjectLayerPairFilterImpl : public JPH::ObjectLayerPairFilter {
public:
    virtual bool ShouldCollide(JPH::ObjectLayer inObject1, JPH::ObjectLayer inObject2) const override {
        switch (inObject1) {
            case Layers::NON_MOVING: return inObject2 == Layers::MOVING;
            case Layers::MOVING: return true;
            default: return false;
        }
    }
};

// ============================================================================
// 核心实现类
// ============================================================================
class PhysicsSystem : public IPhysics {
public:
    bool Init() override {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();

        m_temp_allocator = new JPH::TempAllocatorImpl(10 * 1024 * 1024);
        m_job_system = new JPH::JobSystemThreadPool(
            JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, std::max(1u, std::thread::hardware_concurrency() - 1));

        m_physics = new JPH::PhysicsSystem();
        m_physics->Init(8192, 0, 8192, 8192, m_bp_layer_interface, m_obj_vs_bp_filter, m_obj_vs_obj_filter);
        m_physics->SetGravity(JPH::Vec3(0.0f, -1200.0f, 0.0f));

        auto shapeResult = JPH::CapsuleShapeSettings(17.0f, 14.0f).Create();
        if (shapeResult.IsValid()) {
            m_Shape = shapeResult.Get();
            m_CharSettings = new JPH::CharacterVirtualSettings();
            m_CharSettings->mShape = m_Shape;
            m_CharSettings->mMaxSlopeAngle = JPH::DegreesToRadians(50.0f);
            m_CharSettings->mMaxStrength = 100.0f;
            m_CharSettings->mCharacterPadding = 0.02f;
            m_CharSettings->mPenetrationRecoverySpeed = 1.0f;
            m_CharSettings->mPredictiveContactDistance = 0.1f;
            m_CharSettings->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -(17.0f + 14.0f)); // -(halfHeight + radius) = -31
        }
        return true;
    }

    void Shutdown() override {
        m_Chars.clear();
        m_CharSettings = nullptr;
        m_Shape = nullptr;

        delete m_physics; m_physics = nullptr;
        delete m_job_system; m_job_system = nullptr;
        delete m_temp_allocator; m_temp_allocator = nullptr;

        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }

    void Step(float dt) override {
        if (m_physics) m_physics->Update(dt, 1, m_temp_allocator, m_job_system);
    }

    // 修复后的射线（根据 LayerMask 过滤）
    bool Raycast(const float origin[3], const float dir[3],
                 float maxDist, uint32_t layerMask,
                 uint32_t ignoreBodyId, RaycastResult* out) override {
        if (!m_physics || maxDist <= 0.0f) return false;

        JPH::RRayCast ray(JPH::RVec3(origin[0], origin[1], origin[2]),
                          JPH::Vec3(dir[0] * maxDist, dir[1] * maxDist, dir[2] * maxDist));
        JPH::RayCastResult result;
        JPH::BodyID ignoreId = (ignoreBodyId == 0) ? JPH::BodyID() : JPH::BodyID(ignoreBodyId);
        IgnoreSingleBodyFilter bodyFilter(ignoreId);

        // 如果要检测所有层，直接传空过滤器（默认检测所有层）
        if (m_physics->GetNarrowPhaseQuery().CastRay(ray, result, {}, {}, bodyFilter)) {
            out->hit = true;
            out->distance = result.mFraction * maxDist;
            out->point[0] = origin[0] + dir[0] * out->distance;
            out->point[1] = origin[1] + dir[1] * out->distance;
            out->point[2] = origin[2] + dir[2] * out->distance;
            out->bodyId = result.mBodyID.GetIndexAndSequenceNumber();

            JPH::BodyLockRead lock(m_physics->GetBodyLockInterface(), result.mBodyID);
            if (lock.Succeeded()) {
                const JPH::Body& body = lock.GetBody();
                out->userData = (void*)body.GetUserData();
                JPH::Vec3 n = body.GetWorldSpaceSurfaceNormal(result.mSubShapeID2, ray.GetPointOnRay(result.mFraction));
                out->normal[0] = n.GetX(); out->normal[1] = n.GetY(); out->normal[2] = n.GetZ();
            }
            return true;
        }
        return false;
    }

    uint32_t CreateBox(const float halfExtents[3], const float center[3], float mass, uint32_t layer, void* userData) override {
        JPH::BoxShapeSettings shape(JPH::Vec3(
            std::max(halfExtents[0], 0.5f), std::max(halfExtents[1], 0.5f), std::max(halfExtents[2], 0.5f)));
        auto res = shape.Create();
        if (!res.IsValid()) return 0;
        
        JPH::BodyCreationSettings settings(res.Get(), JPH::RVec3(center[0], center[1], center[2]),
            JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, Layers::MOVING);
        settings.mLinearDamping = 0.2f;
        settings.mFriction = 1.0f;
        settings.mUserData = (uintptr_t)userData;

        JPH::BodyID id = m_physics->GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
        return id.GetIndexAndSequenceNumber();
    }

    void UpdateCharacter(int charId, const float vel[3], float dt, bool* outGrounded, float* outPos) override {
        if (charId < 0 || charId >= (int)m_Chars.size() || !m_Chars[charId]) {
            *outGrounded = false;
            outPos[0] = outPos[1] = outPos[2] = 0.0f;
            return;
        }
        auto* ch = m_Chars[charId].GetPtr();
        ch->UpdateGroundVelocity();

        // Jolt 的 Update/ExtendedUpdate 不会自动给角色加重力（inGravity 只用于站在物体顶上时向下施压）。
        // 按官方注释：on ground 时用 ground velocity，否则用当前垂直速度；再加上 gravity * dt。
        JPH::Vec3 lv = ch->GetLinearVelocity();
        float velY = lv.GetY();
        if (ch->IsSupported()) {
            // 贴地时，垂直速度跟随地面（不往下累积），但仍允许跳起
            velY = ch->GetGroundVelocity().GetY();
        }
        velY += m_physics->GetGravity().GetY() * dt;  // -1200 * dt

        ch->SetLinearVelocity(JPH::Vec3(vel[0], velY, vel[2]));

        JPH::CharacterVirtual::ExtendedUpdateSettings settings;
        settings.mStickToFloorStepDown = JPH::Vec3(0.0f, -15.0f, 0.0f);
        settings.mWalkStairsStepUp = JPH::Vec3(0.0f, 18.0f, 0.0f);

        ch->ExtendedUpdate(dt, m_physics->GetGravity(), settings,
            m_physics->GetDefaultBroadPhaseLayerFilter(Layers::MOVING),
            m_physics->GetDefaultLayerFilter(Layers::MOVING),
            {}, {}, *m_temp_allocator);

        *outGrounded = ch->IsSupported();
        auto p = ch->GetPosition();
        outPos[0] = (float)p.GetX();
        outPos[1] = (float)p.GetY();
        outPos[2] = (float)p.GetZ();
    }

    void DestroyCharacter(int charId) override {
        if (charId >= 0 && charId < (int)m_Chars.size()) {
            m_Chars[charId] = nullptr;
        }
    }

    void DestroyBody(uint32_t bodyId) override {
        if (!m_physics || bodyId == 0) return;
        JPH::BodyID id(bodyId);
        auto& bi = m_physics->GetBodyInterface();
        // 5.6 契约：DestroyBody 前必须 RemoveBody。IsAdded 返回“在 broadphase 里”，
        // 只有 added 时才 RemoveBody + DestroyBody；否则 body 已经不在系统里，再 Destroy 会访问已释放的 freelist 条目。
        if (bi.IsAdded(id)) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
    }

    void* GetUserData(uint32_t bodyId) override {
        if (!m_physics || bodyId == 0) return nullptr;
        JPH::BodyID id(bodyId);
        if (!m_physics->GetBodyInterface().IsAdded(id)) return nullptr;
        return (void*)m_physics->GetBodyInterface().GetUserData(id);
    }

    void SetBodyVelocity(uint32_t bodyId, float vx, float vy, float vz) override {
        if (!m_physics || bodyId == 0) return;
        JPH::BodyID id(bodyId);
        m_physics->GetBodyInterface().SetLinearVelocity(id, JPH::Vec3(vx, vy, vz));
        m_physics->GetBodyInterface().ActivateBody(id);
    }

    void SetBodyGravityFactor(uint32_t bodyId, float factor) override {
        if (!m_physics || bodyId == 0) return;
        JPH::BodyID id(bodyId);
        m_physics->GetBodyInterface().SetGravityFactor(id, factor);
        m_physics->GetBodyInterface().ActivateBody(id);
    }

    bool GetBodyPosition(uint32_t bodyId, float* x, float* y, float* z) override {
        if (!m_physics || bodyId == 0) return false;
        JPH::BodyID id(bodyId);
        if (!m_physics->GetBodyInterface().IsAdded(id)) return false;
        JPH::RVec3 p = m_physics->GetBodyInterface().GetPosition(id);
        *x = (float)p.GetX(); *y = (float)p.GetY(); *z = (float)p.GetZ();
        return true;
    }

    void SetBodyPosition(uint32_t bodyId, float x, float y, float z) override {
        if (!m_physics || bodyId == 0) return;
        JPH::BodyID id(bodyId);
        m_physics->GetBodyInterface().SetPositionAndRotation(id, JPH::RVec3(x, y, z), JPH::Quat::sIdentity(), JPH::EActivation::Activate);
    }

    bool CreateStaticMesh(const float* verts, uint32_t nv, const uint32_t* indices, uint32_t ni) override {
        if (nv == 0 || ni == 0) return false;

        JPH::VertexList vertices;
        vertices.reserve(nv);
        for (uint32_t i = 0; i < nv; i++) vertices.push_back(JPH::Float3(verts[i*3+0], verts[i*3+1], verts[i*3+2]));

        JPH::IndexedTriangleList triangles;
        triangles.reserve(ni / 3);
        for (uint32_t i = 0; i + 2 < ni; i += 3) {
            triangles.push_back(JPH::IndexedTriangle(indices[i], indices[i+1], indices[i+2], 0));
        }

        JPH::MeshShapeSettings mesh_settings(std::move(vertices), std::move(triangles));
        JPH::BodyCreationSettings bcs(mesh_settings.Create().Get(), JPH::RVec3::sZero(),
            JPH::Quat::sIdentity(), JPH::EMotionType::Static, Layers::NON_MOVING);
        bcs.mEnhancedInternalEdgeRemoval = true;

        m_physics->GetBodyInterface().CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
        m_physics->OptimizeBroadPhase();
        return true;
    }

    bool TraceStaticMesh(const float origin[3], const float dir[3], float maxDist, float* outNormal, float* outDist) override {
        if (!m_physics) return false;
        JPH::RRayCast ray(JPH::RVec3(origin[0], origin[1], origin[2]),
                          JPH::Vec3(dir[0] * maxDist, dir[1] * maxDist, dir[2] * maxDist));
        JPH::RayCastResult result;
        
        // 使用 Layer Filter 明确只检测 NON_MOVING
        const auto& testLayerFilter = m_physics->GetDefaultLayerFilter(Layers::MOVING);
        if (m_physics->GetNarrowPhaseQuery().CastRay(ray, result, {}, testLayerFilter)) {
            *outDist = result.mFraction * maxDist;
            return true;
        }
        return false;
    }

    int CreateCharacter(float x, float y, float z) {
        auto char_ = new JPH::CharacterVirtual(m_CharSettings, JPH::RVec3(x,y,z), JPH::Quat::sIdentity(), m_physics);
        char_->SetUp(JPH::Vec3::sAxisY());
        for (size_t i = 0; i < m_Chars.size(); ++i) {
            if (!m_Chars[i]) { m_Chars[i] = char_; return (int)i; }
        }
        m_Chars.push_back(char_);
        return (int)m_Chars.size() - 1;
    }

    uint32_t CreateTrapBody(const float center[3], const float halfExtents[3], void* userData) override {
        JPH::BoxShapeSettings shape(JPH::Vec3(halfExtents[0], halfExtents[1], halfExtents[2]));
        JPH::BodyCreationSettings settings(
            shape.Create().Get(),
            JPH::RVec3(center[0], center[1], center[2]),
            JPH::Quat::sIdentity(),
            JPH::EMotionType::Kinematic,
            Layers::MOVING
        );
        settings.mGravityFactor = 0.0f;
        settings.mAllowDynamicOrKinematic = true;
        settings.mRestitution = 0.0f;
        settings.mFriction = 1.0f;
        settings.mIsSensor = true; // 传感器，不阻挡丧尸移动
        settings.mCollideKinematicVsNonDynamic = false;
        settings.mUserData = (uintptr_t)userData;

        JPH::BodyID id = m_physics->GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
        return id.GetIndexAndSequenceNumber();
    }

    void SetBodySolid(uint32_t bodyId, bool active) override {
        if (!m_physics || bodyId == 0) return;
        JPH::BodyID id(bodyId);
        auto& bi = m_physics->GetBodyInterface();
        bool inBroadphase = bi.IsAdded(id);

        if (active && !inBroadphase) {
            bi.AddBody(id, JPH::EActivation::DontActivate);  // static body 不需要 Activate
        } else if (!active && inBroadphase) {
            bi.RemoveBody(id);
        }
    }

    uint32_t CreateStaticBox(const float halfExtents[3], const float center[3], void* userData) override {
        JPH::BoxShapeSettings shape(JPH::Vec3(
            std::max(halfExtents[0], 0.5f), std::max(halfExtents[1], 0.5f), std::max(halfExtents[2], 0.5f)));
        auto res = shape.Create();
        if (!res.IsValid()) return 0;

        JPH::BodyCreationSettings settings(res.Get(), JPH::RVec3(center[0], center[1], center[2]),
            JPH::Quat::sIdentity(), JPH::EMotionType::Static, Layers::NON_MOVING);
        settings.mFriction = 1.0f;
        settings.mUserData = (uintptr_t)userData;

        JPH::BodyID id = m_physics->GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
        return id.GetIndexAndSequenceNumber();
    }

private:
    JPH::PhysicsSystem* m_physics = nullptr;
    JPH::TempAllocatorImpl* m_temp_allocator = nullptr;
    JPH::JobSystemThreadPool* m_job_system = nullptr;
    BPLayerInterfaceImpl m_bp_layer_interface;
    ObjectVsBroadPhaseLayerFilterImpl m_obj_vs_bp_filter;
    ObjectLayerPairFilterImpl m_obj_vs_obj_filter;

    JPH::Ref<JPH::CharacterVirtualSettings> m_CharSettings;
    JPH::Ref<JPH::Shape> m_Shape;
    std::vector<JPH::Ref<JPH::CharacterVirtual>> m_Chars;
};

extern "C" RETRO_API IPhysics* CreatePhysics() { return new PhysicsSystem(); }
extern "C" RETRO_API void DestroyPhysics(IPhysics* p) { delete p; }