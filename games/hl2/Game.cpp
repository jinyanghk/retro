#include "IGame.h"
#include "EngineContext.h"
#include "World.h"
#include "IPlatform.h"
#include "IRenderer.h"
#include "IPhysics.h"
#include "IFileSystem.h"
#include "MapData.h"
#include "PlayerState.h"
#include "EntityFactory.h"
#include "IAudio.h"
#include "IConsole.h"
#include "RetroAPI.h"
#include "IMapLoader.h"
#include "WeaponTable.h"

#include "aiscripted_schedule.h"
#include "func_door.h"
#include "func_physbox.h"
#include "game_ragdoll_manager.h"
#include "item_ammo_357.h"
#include "item_ammo_smg1_grenade.h"
#include "item_battery.h"
#include "item_healthkit.h"
#include "item_item_crate.h"
#include "item_suit.h"
#include "math_counter.h"
#include "npc_bullseye.h"
#include "npc_crow.h"
#include "npc_enemyfinder.h"
#include "npc_headcrab_black.h"
#include "npc_headcrab.h"
#include "npc_maker.h"
#include "npc_monk.h"
#include "npc_template_maker.h"
#include "npc_zombie_torso.h"
#include "npc_zombie.h"
#include "point_angularvelocitysensor.h"
#include "point_enable_motion_fixup.h"
#include "point_spotlight.h"
#include "point_template.h"
#include "prop_door_rotating.h"
#include "prop_dynamic.h"
#include "prop_physics_override.h"
#include "prop_physics.h"
#include "prop_ragdoll.h"
#include "shadow_control.h"
#include "trigger_multiple.h"
#include "weapon_357.h"
#include "weapon_crowbar.h"
#include "weapon_frag.h"
#include "weapon_physcannon.h"
#include "weapon_pistol.h"
#include "weapon_smg1.h"

#include <iostream>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cstring>

void RegisterGameEntities(EntityFactory& factory) {
    factory.Register("aiscripted_schedule", []() { return std::make_unique<aiscripted_schedule>(); });
    factory.Register("func_door", []() { return std::make_unique<func_door>(); });
    factory.Register("func_physbox", []() { return std::make_unique<func_physbox>(); });
    factory.Register("game_ragdoll_manager", []() { return std::make_unique<game_ragdoll_manager>(); });
    factory.Register("item_ammo_357", []() { return std::make_unique<item_ammo_357>(); });
    factory.Register("item_ammo_smg1_grenade", []() { return std::make_unique<item_ammo_smg1_grenade>(); });
    factory.Register("item_battery", []() { return std::make_unique<item_battery>(); });
    factory.Register("item_healthkit", []() { return std::make_unique<item_healthkit>(); });
    factory.Register("item_item_crate", []() { return std::make_unique<item_item_crate>(); });
    factory.Register("item_suit", []() { return std::make_unique<item_suit>(); });
    factory.Register("math_counter", []() { return std::make_unique<math_counter>(); });
    factory.Register("npc_bullseye", []() { return std::make_unique<npc_bullseye>(); });
    factory.Register("npc_crow", []() { return std::make_unique<npc_crow>(); });
    factory.Register("npc_enemyfinder", []() { return std::make_unique<npc_enemyfinder>(); });
    factory.Register("npc_headcrab_black", []() { return std::make_unique<npc_headcrab_black>(); });
    factory.Register("npc_headcrab", []() { return std::make_unique<npc_headcrab>(); });
    factory.Register("npc_maker", []() { return std::make_unique<npc_maker>(); });
    factory.Register("npc_monk", []() { return std::make_unique<npc_monk>(); });
    factory.Register("npc_template_maker", []() { return std::make_unique<npc_template_maker>(); });
    factory.Register("npc_zombie_torso", []() { return std::make_unique<npc_zombie_torso>(); });
    factory.Register("npc_zombie", []() { return std::make_unique<npc_zombie>(); });
    factory.Register("point_angularvelocitysensor", []() { return std::make_unique<point_angularvelocitysensor>(); });
    factory.Register("point_enable_motion_fixup", []() { return std::make_unique<point_enable_motion_fixup>(); });
    factory.Register("point_spotlight", []() { return std::make_unique<point_spotlight>(); });
    factory.Register("point_template", []() { return std::make_unique<point_template>(); });
    factory.Register("prop_door_rotating", []() { return std::make_unique<prop_door_rotating>(); });
    factory.Register("prop_dynamic", []() { return std::make_unique<prop_dynamic>(); });
    factory.Register("prop_physics_override", []() { return std::make_unique<prop_physics_override>(); });
    factory.Register("prop_physics", []() { return std::make_unique<prop_physics>(); });
    factory.Register("prop_ragdoll", []() { return std::make_unique<prop_ragdoll>(); });
    factory.Register("shadow_control", []() { return std::make_unique<shadow_control>(); });
    factory.Register("trigger_multiple", []() { return std::make_unique<trigger_multiple>(); });
    factory.Register("weapon_357", []() { return std::make_unique<weapon_357>(); });
    factory.Register("weapon_crowbar", []() { return std::make_unique<weapon_crowbar>(); });
    factory.Register("weapon_frag", []() { return std::make_unique<weapon_frag>(); });
    factory.Register("weapon_physcannon", []() { return std::make_unique<weapon_physcannon>(); });
    factory.Register("weapon_pistol", []() { return std::make_unique<weapon_pistol>(); });
    factory.Register("weapon_smg1", []() { return std::make_unique<weapon_smg1>(); });
}

static char ScancodeToChar(uint32_t sc) {
    // 数字 1-9, 0
    if (sc >= 30 && sc <= 38) return '1' + (sc - 30);
    if (sc == 39) return '0';
    // 字母 a-z（SDL scancode 4-29 是 a-z）
    if (sc >= 4 && sc <= 29) return 'a' + (sc - 4);
    // 空格
    if (sc == 44) return ' ';
    return 0;
}

struct ConsoleUserData {
    World* world;
    IConsole* console;
    void* game;
};

class HL2Game : public IGame {
public:
bool Initialize(EngineContext* ctx) override {
        if (!ctx || ctx->abiVersion != RETRO_ENGINE_ABI_VERSION || !ctx->mapLoader) {
            std::cerr << "[HL2Game] Invalid EngineContext or ABI version mismatch!\n";
            return false;
        }
        m_ctx = ctx;
        std::cout << "[HL2Game] Initializing...\n";

        // 1. 创建 World
        m_world = CreateWorld();
        m_world->Init(ctx);

        // 从 ctx 拿到工厂指针并注册
        EntityFactory* factory = static_cast<EntityFactory*>(m_ctx->entityFactory);
        if (factory) {
            RegisterGameEntities(*factory);
        }

        // 2. 通过 IMapLoader 接口加载地图（自动通过 IFileSystem 解析 gameRoot）
        if (!m_ctx->mapLoader->LoadMapBVH("maps/d1_town_01.bvh", m_mapData)) {
            std::cerr << "Failed to load map!\n";
            return false;
        }

        m_ctx->physics->CreateStaticMesh(
            m_mapData.collisionVerts.data(), m_mapData.cnv,
            m_mapData.collisionIndices.data(), m_mapData.cni
        );
        m_world->LoadFromMap(m_mapData);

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

        m_consoleData.world = m_world;
        m_consoleData.game = this;
        m_consoleData.console = m_ctx->console;
        // 测试命令：打印相机位置
        m_ctx->console->RegisterCommand("pos", [](const char** args, int argCount, void* userData) {
            auto* d = static_cast<ConsoleUserData*>(userData);
            auto& p = d->world->GetPlayer();
            char buf[128];
            snprintf(buf, sizeof(buf), "Player pos: %.1f, %.1f, %.1f", p.pos.x, p.pos.y, p.pos.z);
            d->console->Print(buf);
        }, &m_consoleData);


        m_ctx->console->RegisterCommand("navdebug", [](const char** args, int argCount, void* userData) {
            auto* d = static_cast<ConsoleUserData*>(userData);
            auto* game = static_cast<HL2Game*>(d->game);
            game->m_navDebug = !game->m_navDebug;
            d->console->Print(game->m_navDebug ? "Nav debug ON" : "Nav debug OFF");
        }, &m_consoleData);

        return true;
    }

    void OnEvent(const PlatformEvent& e) override {
        if (e.type != PlatformEvent::KeyDown) return;

        // 1. ~ 键：始终切换控制台（无论当前是否可见）
        if (e.key == 53) {
            m_ctx->console->ToggleVisible();
            bool visible = m_ctx->console->IsVisible();
            m_mouseCaptured = !visible;
            m_ctx->platform->SetRelativeMouse(m_mouseCaptured);
            return;
        }

        // 2. 控制台可见时：所有按键都喂给控制台，不走游戏逻辑
        if (m_ctx->console->IsVisible()) {
            if (e.key == 40) {          // Enter
                m_ctx->console->SubmitInput();
            } else if (e.key == 42) {   // Backspace
                m_ctx->console->BackspaceInput();
            } else {
                char c = ScancodeToChar(e.key);
                if (c != 0) m_ctx->console->AddInputChar(c);
            }
            return; // 控制台开着时，不再处理游戏按键
        }

        // 3. 游戏逻辑（控制台不可见时）
        if (e.key == 41) { // ESC
            m_mouseCaptured = !m_mouseCaptured;
            m_ctx->platform->SetRelativeMouse(m_mouseCaptured);
        }
        else if (e.key == 30) { m_currentWeapon = 0; m_weaponSwitchCooldown = 0.3f; }
        else if (e.key == 31) { m_currentWeapon = 1; m_weaponSwitchCooldown = 0.3f; }
        else if (e.key == 32) { m_currentWeapon = 2; m_weaponSwitchCooldown = 0.3f; }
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

        // 👇 --- 4. 武器开火 ---
        // 检测鼠标左键是否按下（SDL 左键通常是 1）
        // 如果你在 platform 层没暴露鼠标按键，临时用键盘 F 键代替：m_ctx->platform->IsKeyDown(9)
        bool primaryFire = m_mouseCaptured && !m_ctx->console->IsVisible() && m_ctx->platform->IsMouseButtonDown(1);
        
        static float fireCooldown = 0.0f;
        if (fireCooldown > 0.0f) fireCooldown -= dt;

        if (m_weaponSwitchCooldown > 0.0f) m_weaponSwitchCooldown -= dt;

        // 在 Update 里开火的时候
        if (primaryFire && fireCooldown <= 0.0f &&  m_weaponSwitchCooldown <= 0.0f) {
            fireCooldown = 0.15f;
            FireHitscan(p);
            
            // 👇 触发开火动画状态
            m_weaponAnimState = 1;
            m_weaponAnimTimer = 0.25f; // 动画大概播放 0.25 秒
        }

        // 状态机倒计时
        if (m_weaponAnimTimer > 0.0f) {
            m_weaponAnimTimer -= dt;
            if (m_weaponAnimTimer <= 0.0f) {
                m_weaponAnimState = 0; // 回到待机
            }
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

    // 👇 新增射线检测函数
    void FireHitscan(PlayerState& p) {
        glm::vec3 eyePos = p.GetEyePos();
        glm::vec3 dir = p.GetForward();

        // 👇 1. 播放枪声
        // 因为我们现在固定是手枪，直接从表里拿路径
        const auto& data = GetWeaponViewTable().at(m_currentWeapon); 
        float soundPos[3] = { eyePos.x, eyePos.y, eyePos.z };
        m_ctx->audio->PlaySfxByPath(data.fireSound.c_str(), soundPos, 1.0f, false);

        float o[3] = { eyePos.x, eyePos.y, eyePos.z };
        float d[3] = { dir.x, dir.y, dir.z };
        RaycastResult rr;
        
        // 从眼位发射射线，最远 4000 米，检测所有层（0x3）
        if (m_ctx->physics->Raycast(o, d, 4000.0f, 0x3, m_playerBody, &rr) && rr.hit) {
            printf("[Fire] Hit body at distance %.1f\n", rr.distance);
            
            if (rr.userData) {
                // 你之前把 Entity* 存在了物理引擎的 userData 里
                Entity* hitEntity = static_cast<Entity*>(rr.userData);
                printf("[Fire] Hit Entity: %s!\n", hitEntity->GetClassname().c_str());
                
                // 造成 25 点伤害，并附加一个沿着射线方向的力（把木箱打飞）
                glm::vec3 force = dir * 500.0f;
                hitEntity->TakeDamage(*m_world, 25.0f, nullptr, force);
            }
        }
    }

    void Render() override {
        // 1. 计算相机
        glm::vec3 eye = m_world->GetPlayer().GetEyePos();
        glm::vec3 forward = m_world->GetPlayer().GetForward();
        glm::vec3 up(0.0f, 1.0f, 0.0f);
        
        glm::mat4 view = glm::lookAt(eye, eye + forward, up);
        glm::mat4 proj = glm::perspective(glm::radians(85.0f), 1280.0f / 720.0f, 0.1f, 100000.0f);
        
        float viewArr[16], projArr[16], posArr[3] = { eye.x, eye.y, eye.z };
        memcpy(viewArr, glm::value_ptr(view), sizeof(viewArr));
        memcpy(projArr, glm::value_ptr(proj), sizeof(projArr));

        m_ctx->renderer->SetCamera(viewArr, projArr, posArr);

        // 2. 提交地图（只提交一次）
        if (!m_mapSubmitted) {
            // 转换材质组
            std::vector<MapMaterialGroupPOD> groups;
            for (auto& g : m_mapData.materialGroups) {
                MapMaterialGroupPOD pod{};
                strncpy(pod.name, g.name.c_str(), 63);
                pod.indexOffset = g.indexOffset;
                pod.indexCount = g.indexCount;
                groups.push_back(pod);
            }

            m_ctx->renderer->SubmitMap(
                m_mapData.verts.data(), m_mapData.nv,
                m_mapData.indices.data(), m_mapData.ni,
                groups.data(), (uint32_t)groups.size()
            );
            m_mapSubmitted = true;
        }

        // 临时的：每帧提交 nav graph 的连线
        if (m_navDebug)
        {
            std::vector<DebugLine> lines;
            const auto& nodes = m_world->GetFilteredNavNodes();
            for (const auto& node : nodes) {
                for (uint32_t link : node.links) {
                    if (link < nodes.size()) {
                        DebugLine l;
                        l.a[0] = node.pos.x; l.a[1] = node.pos.y; l.a[2] = node.pos.z;
                        l.b[0] = nodes[link].pos.x; l.b[1] = nodes[link].pos.y; l.b[2] = nodes[link].pos.z;
                        l.color[0] = 0.0f; l.color[1] = 1.0f; l.color[2] = 0.0f;
                        lines.push_back(l);
                    }
                }
            }
            if (!lines.empty()) {
                m_ctx->renderer->SubmitDebugLines(lines.data(), (uint32_t)lines.size());
            }
        }        

        std::vector<EntityRenderData> entities;
        m_world->GetRenderEntities(entities);

        // 把通用数据转换为渲染用的 POD
        std::vector<GameRenderBoxPOD> boxes;
        for (const auto& e : entities) {
            GameRenderBoxPOD box{};
            box.center[0] = e.center[0];
            box.center[1] = e.center[1];
            box.center[2] = e.center[2];
            
            // 映射大小
            box.halfExtents[0] = e.halfExtents[0];
            box.halfExtents[1] = e.halfExtents[1];
            box.halfExtents[2] = e.halfExtents[2];
            
            // 👇 关键！补上这两行
            box.entityType = e.entityType;
            box.animState = e.animState; 

            strncpy(box.modelName, e.modelName, 255); // 👈 用真实的模型名

            boxes.push_back(box);
        }

        if (!boxes.empty()) {          
            m_ctx->renderer->SubmitEntities(boxes.data(), (uint32_t)boxes.size());
        }        

        GameRenderSnapshotPOD snap{};
        snap.boxes = nullptr; 
        snap.boxCount = 0;
        
        const auto& data = GetWeaponViewTable().at(m_currentWeapon);

        strncpy(snap.weaponModelPath, data.modelPath.c_str(), 255);
        
        snap.weaponOffset[0] = data.offset.x;
        snap.weaponOffset[1] = data.offset.y;
        snap.weaponOffset[2] = data.offset.z;
        
        snap.weaponRotation[0] = data.rotation.x;
        snap.weaponRotation[1] = data.rotation.y;
        snap.weaponRotation[2] = data.rotation.z;
        
        snap.weaponScale[0] = data.scale.x;
        snap.weaponScale[1] = data.scale.y;
        snap.weaponScale[2] = data.scale.z;

        snap.weaponAnimState = m_weaponAnimState;

        m_ctx->renderer->SubmitGameSnapshot(&snap);      

        m_ctx->renderer->SetPlayerHealth(m_world->GetPlayer().health);
       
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
    bool m_mapSubmitted = false;
    MapData m_mapData;
    bool m_mouseCaptured = true;
    int m_weaponAnimState = 0;
    float m_weaponAnimTimer = 0.0f;    
    int m_currentWeapon = 0; // 0=手枪, 1=弩, 2=重力枪
    float m_weaponSwitchCooldown = 0.0f;
    ConsoleUserData m_consoleData{};
    bool m_navDebug = false;
};

RETRO_EXTERN_C IGame* CreateGame(EngineContext* ctx) { return new HL2Game(); }
RETRO_EXTERN_C void DestroyGame(IGame* game) { delete game; }