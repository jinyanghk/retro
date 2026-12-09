#include "Level.h"
#include "World.h"
#include "Weapon.h"
#include "Player.h"
#include "Physics.h"
#include "entities/func_door.h"
#include "entities/func_physbox.h"
#include "entities/prop_physics.h"
#include "entities/npc_zombie.h"
#include <cstring>
#include <algorithm>
#include <vector>
#include <glm/gtc/type_ptr.hpp>

std::string currentMap = "";

namespace {
    World g_world;
    WeaponState g_weapon;
    std::vector<GameRenderBox> g_renderBoxes;
    GameRenderSnapshot g_renderSnapshot{};

    glm::vec3 ComputeViewDir(float yawDeg, float pitchDeg) {
        float yaw = glm::radians(yawDeg);
        float pitch = glm::radians(pitchDeg);
        return glm::normalize(glm::vec3(
            std::cos(yaw) * std::cos(pitch),
            std::sin(pitch),
            std::sin(yaw) * std::cos(pitch)
        ));
    }

    void RebuildRenderSnapshot() {
        g_renderBoxes.clear();

        for (const auto& entPtr : g_world.GetEntities()) {
            const Entity* ent = entPtr.get();
            if (!ent || ent->IsPendingKill()) continue;

            GameRenderBox box{};
            std::string cls = ent->GetClassname();

            // 1. 僵尸（最优先拦截，直接用字符串匹配，绝不走 dynamic_cast 避免意外）
            if (cls == "npc_zombie") {
                auto* zombie = dynamic_cast<const npc_zombie*>(ent);
                box.center = ent->GetPosition() + glm::vec3(0.0f, 36.0f, 0.0f);
                box.halfExtents = glm::vec3(16.0f, 36.0f, 16.0f);
                box.color = glm::vec3(0.20f, 0.65f, 0.25f); 
                box.yaw = zombie->GetYaw();  // 👈 一定要传真实朝向！
                box.entityType = 3;          
                box.animState = zombie->GetRenderState(); // 👈 传真实动作状态

                // 👈 加上这一句
                strncpy(box.modelName, zombie->GetRenderModel().c_str(), sizeof(box.modelName) - 1);

                g_renderBoxes.push_back(box);
                continue;
            }        // 处理所有有模型但不需要骨骼动画的实体（包括道具和地上的武器）
            else if (cls.find("weapon_") == 0 || cls.find("item_") == 0) {
                std::string modelPath = ent->GetRenderModel();
                if (!modelPath.empty()) {
                    box.center = ent->GetPosition() + glm::vec3(0, 32, 0); // 武器通常悬浮或者贴地
                    box.halfExtents = glm::vec3(16.0f);
                    box.color = glm::vec3(1.0f);
                    box.yaw = 0.0f;
                    box.entityType = 2; // 当成静态道具处理
                    strncpy(box.modelName, modelPath.c_str(), sizeof(box.modelName) - 1);
                    g_renderBoxes.push_back(box);
                }
                continue;
            }

            // 2. 门
            if (const auto* door = dynamic_cast<const func_door*>(ent)) {
                glm::vec3 mins = door->GetCurrentMins();
                glm::vec3 maxs = door->GetCurrentMaxs();
                box.center = (mins + maxs) * 0.5f;
                box.halfExtents = (maxs - mins) * 0.5f;
                box.color = glm::vec3(0.45f, 0.35f, 0.25f);
                box.yaw = 0.0f;
                box.entityType = 1;
            } 
            else if (const auto* prop = dynamic_cast<const prop_physics*>(ent)) {
                box.center = prop->GetPosition();
                box.halfExtents = prop->GetHalfExtents();
                box.yaw = 0.0f;
                box.entityType = 2;

                // 👈 读取真实模型路径
                std::string modelStr = prop->GetModelName();
                //printf("[Level] Prop model: '%s'\n", modelStr.c_str()); // 👈 加上这句！
                
                // 把 "models/xxx.mdl" 替换成 "models/xxx.gltf"
                if (modelStr.length() > 4) {
                    modelStr = modelStr.substr(0, modelStr.length() - 4) + ".gltf"; 
                }
                
                // 塞进快照
                strncpy(box.modelName, modelStr.c_str(), sizeof(box.modelName) - 1);
                
                // 颜色作为兜底（万一模型没加载出来）
                box.color = glm::vec3(0.5f, 0.5f, 0.5f); 
            }
            // 3. 纯几何物理块
            else if (const auto* phys = dynamic_cast<const func_physbox*>(ent)) {
                box.center = phys->GetPosition();
                box.halfExtents = phys->GetHalfExtents();
                box.color = glm::vec3(0.60f, 0.50f, 0.35f);
                box.yaw = 0.0f;
                box.entityType = 0;
                box.modelName[0] = '\0'; 
            }
            else {
                continue;
            }
            
            g_renderBoxes.push_back(box);
        }

        g_renderSnapshot.boxes = g_renderBoxes.data();
        g_renderSnapshot.boxCount = static_cast<int>(g_renderBoxes.size());
        g_renderSnapshot.activeWeapon = static_cast<int>(g_weapon.current);
        g_renderSnapshot.holdingObject = (g_weapon.heldEntityId != 0);
        g_renderSnapshot.recoilTimer = g_weapon.fireCooldown;
        g_renderSnapshot.recoilDuration = 0.25f;

        if (g_weapon.heldEntityId != 0) {
            if (Entity* held = g_world.GetEntityById(g_weapon.heldEntityId)) {
                glm::vec3 p = held->GetPosition();
                g_renderSnapshot.heldCenter = {p.x, p.y, p.z};
            }
        }

        auto& table = GetWeaponViewTable();
        if (table.count(static_cast<int>(g_weapon.current))) {
            g_renderSnapshot.weaponView = table.at(static_cast<int>(g_weapon.current));
        }

        if (g_weapon.fireCooldown > 0.0f) {
            g_renderSnapshot.weaponAnimState = 1; // Fire 动画
        } else {
            g_renderSnapshot.weaponAnimState = 0; // Idle 动画
        }
    }
}

void InitLevel(const MapData& mapData, PlayerState& outPlayer) {
    ReleaseHeldObject(g_weapon, g_world);
    g_weapon = WeaponState{};
    g_renderBoxes.clear();

    g_world.LoadFromMap(mapData);

    // 👈 从 World 获取刚刚解析好的出生点
    glm::vec3 spawnPos = g_world.GetPlayerStartPos();
    glm::vec3 spawnAngles = g_world.GetPlayerStartAngles();
    
    outPlayer.pos = spawnPos + glm::vec3(0.0f, 36.0f, 0.0f);
    outPlayer.camYaw = spawnAngles.y; 
    outPlayer.camPitch = 0.0f;
    outPlayer.camYaw = 0.0f;
    outPlayer.vel = glm::vec3(0.0f);

    g_world.SetPlayerState(outPlayer.pos, outPlayer.health);
    RebuildRenderSnapshot();
}

void UpdateLevel(PlayerState& player, const LevelInput& input, float dt) {
    g_world.SetPlayerState(player.pos, player.health);

    if (input.switchWeaponSlot >= 0 && input.switchWeaponSlot <= 2) {
        g_weapon.current = static_cast<WeaponType>(input.switchWeaponSlot);
    }

    glm::vec3 eyePos = player.GetEyePos();
    glm::vec3 viewDir = player.GetForward();

    // 1. Player +use ('E' key)
    if (input.useJustPressed) {
        WorldRaycastHit useHit = g_world.Raycast(eyePos, viewDir, 85.0f);
        if (useHit.hit && useHit.entity) {
            useHit.entity->Use(g_world, nullptr);
        }
    }

    // 2. Active weapon & Gravity Gun
    UpdateWeapon(g_weapon, g_world, eyePos, viewDir,
                 input.primaryDown, input.primaryJustPressed, input.secondaryJustPressed, dt);

    // 3. Entity thinking & Hammer I/O
    g_world.Update(dt);

    // 4. Apply any damage dealt to the player this tick
    float dmg = g_world.ConsumePlayerDamage();
    if (dmg > 0.0f) {
        player.health = std::max(0.0f, player.health - dmg);
    }

    // 5. Cache POD render snapshot for retro executable
    RebuildRenderSnapshot();
}

void CleanupLevel() {
    ReleaseHeldObject(g_weapon, g_world);
    g_world.Clear();
    g_renderBoxes.clear();
    g_renderSnapshot = GameRenderSnapshot{};
}

GameRenderSnapshot GetGameRenderSnapshot() {
    return g_renderSnapshot;
}

bool PollLevelChange(char* outNextMap, size_t maxLen) {
    if (!g_world.HasPendingLevelChange() || !outNextMap || maxLen == 0) {
        return false;
    }
    std::string next = g_world.ConsumePendingLevelChange();
    std::strncpy(outNextMap, next.c_str(), maxLen - 1);
    outNextMap[maxLen - 1] = '\0';
    return true;
}

std::vector<ZombieDebugInfo> GetZombieDebugInfo() {
    std::vector<ZombieDebugInfo> out;
    for (const auto& ent : g_world.GetEntities()) {
        if (auto* z = dynamic_cast<npc_zombie*>(ent.get())) {
            ZombieDebugInfo info;
            info.pos = z->GetPosition();
            info.state = z->GetRenderState();
            info.path = z->GetPath(); // 👈 把路径拷出来
            out.push_back(info);
        }
    }
    return out;
}

glm::vec3 GetLevelStartPos() {
    return g_world.GetPlayerStartPos();
}