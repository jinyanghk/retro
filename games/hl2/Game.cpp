#include "IGame.h"
#include "EngineContext.h"
#include "World.h"
#include "IPlatform.h"
#include "IRenderer.h"
#include "IPhysics.h"
#include "IFileSystem.h"
#include "MapData.h"
#include "PlayerState.h"
#include <iostream>
#include <cmath>

// 假设你在 libengine 里导出了 LoadMapBVH
extern "C" __declspec(dllimport) bool LoadMapBVH(const char* filename, MapData& outData);

class HL2Game : public IGame {
public:
    bool Initialize(EngineContext* ctx) override {
        m_ctx = ctx;
        std::cout << "[HL2Game] Initializing...\n";

        m_ctx->fs->Init("../hl2/");
        
        // 1. 创建 World
        m_world = CreateWorld();
        m_world->Init(ctx);

        // 2. 加载地图
        MapData mapData;
        if (!LoadMapBVH("../hl2/maps/d1_town_01.bvh", mapData)) {
            std::cerr << "Failed to load map!\n";
            return false;
        }
        m_world->LoadFromMap(mapData);
        m_ctx->physics->CreateStaticMesh(
            mapData.collisionVerts.data(), mapData.cnv,
            mapData.collisionIndices.data(), mapData.cni
        );

        // 3. 生成玩家
        PlayerState& player = m_world->GetPlayer();
        player.pos = m_world->GetPlayerStartPos();
        player.pos.y += 36.0f; // 抬高一点防卡地
        
        // 创建玩家物理体
        float center[3] = { player.pos.x, player.pos.y, player.pos.z };
        float halfExtents[3] = { 16.0f, 36.0f, 16.0f };
        m_playerBody = m_ctx->physics->CreateBox(halfExtents, center, 1.0f, 1, nullptr);
        m_world->SetPlayerBodyId(m_playerBody);

        m_ctx->platform->SetRelativeMouse(true);
        return true;
    }

    void OnEvent(const PlatformEvent& e) override {
        if (e.type == PlatformEvent::KeyDown && e.key == 1) { // ESC 键
            m_ctx->platform->SetRelativeMouse(false);
        }
    }

    void Update(float dt) override {
        PlayerState& p = m_world->GetPlayer();
        
        // --- 1. 鼠标视角 ---
        float dx, dy;
        m_ctx->platform->GetMouseDelta(&dx, &dy);
        p.camYaw += dx * p.mouseSensitivity;
        p.camPitch -= dy * p.mouseSensitivity;
        if (p.camPitch > 89.0f) p.camPitch = 89.0f;
        if (p.camPitch < -89.0f) p.camPitch = -89.0f;

        // --- 2. WASD 移动 ---
        float yawRad = p.camYaw * 3.14159f / 180.0f;
        float forwardX = std::cos(yawRad);
        float forwardZ = std::sin(yawRad);
        float rightX = -forwardZ;
        float rightZ = forwardX;

        float moveX = 0, moveZ = 0;
        if (m_ctx->platform->IsKeyDown(26)) { moveX += forwardX; moveZ += forwardZ; } // W
        if (m_ctx->platform->IsKeyDown(22)) { moveX -= forwardX; moveZ -= forwardZ; } // S
        if (m_ctx->platform->IsKeyDown(7))  { moveX += rightX; moveZ += rightZ; }     // D
        if (m_ctx->platform->IsKeyDown(4))  { moveX -= rightX; moveZ -= rightZ; }     // A

        float len = std::sqrt(moveX * moveX + moveZ * moveZ);
        if (len > 0.001f) {
            moveX /= len; moveZ /= len;
            p.vel.x = moveX * p.moveSpeed;
            p.vel.z = moveZ * p.moveSpeed;
        } else {
            p.vel.x = 0; p.vel.z = 0;
        }

        // --- 3. 跳跃 ---
        if (m_ctx->platform->IsKeyDown(44) && p.isGrounded) { // Space
            p.vel.y = p.jumpSpeed;
            p.isGrounded = false;
        }

        // --- 4. 更新玩家物理 ---
        m_world->UpdatePlayer(dt);
        
        // --- 5. 更新世界和物理 ---
        m_world->Update(dt);
        m_ctx->physics->Step(dt);

        // --- 6. 同步物理位置 ---
        float px, py, pz;
        if (m_ctx->physics->GetBodyPosition(m_playerBody, &px, &py, &pz)) {
            // 如果你用 Kinematic 也可以 SetBodyPosition 同步
        }
    }

    void Render() override {
        // 这里以后加上 SubmitMap 和 SubmitGameSnapshot
    }

    void Shutdown() override {
        if (m_world) {
            DestroyWorld(m_world);
            m_world = nullptr;
        }
    }

private:
    EngineContext* m_ctx = nullptr;
    World* m_world = nullptr;
    uint32_t m_playerBody = 0;
};

extern "C" __declspec(dllexport) IGame* CreateGame(EngineContext* ctx) { return new HL2Game(); }
extern "C" __declspec(dllexport) void DestroyGame(IGame* game) { delete game; }