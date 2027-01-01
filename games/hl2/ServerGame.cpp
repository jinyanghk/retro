#include "IServerGame.h"
#include "EngineContext.h"
#include "World.h"
#include "IPhysics.h"
#include "MapData.h"
#include "PlayerState.h"
#include "EntityFactory.h"
#include "IAudio.h"
#include "IConsole.h"
#include "RetroAPI.h"
#include "IMapLoader.h"
#include "WeaponTable.h"

// Include all entity headers from Game.cpp ...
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
#include "logic_relay.h"
#include "logic_auto.h"
#include "filter_activator_name.h"
#include "filter_activator_class.h"
#include "env_fire.h"
#include "env_spark.h"
#include "trigger_once.h"
#include "env_steam.h"
#include "scripted_sequence.h"
#include "ambient_generic.h"
#include "func_brush.h"
#include "logic_timer.h"
#include "env_firesource.h"
#include "logic_choreographed_scene.h"
#include "func_door_rotating.h"
#include "env_microphone.h"

#include "../shared/prop_static.h"
#include "../shared/light.h"

#include <iostream>
#include <cmath>
#include <cstring>
#include <algorithm>

static void RegisterServerEntities(EntityFactory &factory)
{
    factory.Register("aiscripted_schedule", []()
                     { return std::make_unique<aiscripted_schedule>(); });
    factory.Register("func_door", []()
                     { return std::make_unique<func_door>(); });
    factory.Register("func_physbox", []()
                     { return std::make_unique<func_physbox>(); });
    factory.Register("game_ragdoll_manager", []()
                     { return std::make_unique<game_ragdoll_manager>(); });
    factory.Register("item_ammo_357", []()
                     { return std::make_unique<item_ammo_357>(); });
    factory.Register("item_ammo_smg1_grenade", []()
                     { return std::make_unique<item_ammo_smg1_grenade>(); });
    factory.Register("item_battery", []()
                     { return std::make_unique<item_battery>(); });
    factory.Register("item_healthkit", []()
                     { return std::make_unique<item_healthkit>(); });
    factory.Register("item_item_crate", []()
                     { return std::make_unique<item_item_crate>(); });
    factory.Register("item_suit", []()
                     { return std::make_unique<item_suit>(); });
    factory.Register("math_counter", []()
                     { return std::make_unique<math_counter>(); });
    factory.Register("npc_bullseye", []()
                     { return std::make_unique<npc_bullseye>(); });
    factory.Register("npc_crow", []()
                     { return std::make_unique<npc_crow>(); });
    factory.Register("npc_enemyfinder", []()
                     { return std::make_unique<npc_enemyfinder>(); });
    factory.Register("npc_headcrab_black", []()
                     { return std::make_unique<npc_headcrab_black>(); });
    factory.Register("npc_headcrab", []()
                     { return std::make_unique<npc_headcrab>(); });
    factory.Register("npc_maker", []()
                     { return std::make_unique<npc_maker>(); });
    factory.Register("npc_monk", []()
                     { return std::make_unique<npc_monk>(); });
    factory.Register("npc_template_maker", []()
                     { return std::make_unique<npc_template_maker>(); });
    factory.Register("npc_zombie_torso", []()
                     { return std::make_unique<npc_zombie_torso>(); });
    factory.Register("npc_zombie", []()
                     { return std::make_unique<npc_zombie>(); });
    factory.Register("point_angularvelocitysensor", []()
                     { return std::make_unique<point_angularvelocitysensor>(); });
    factory.Register("point_enable_motion_fixup", []()
                     { return std::make_unique<point_enable_motion_fixup>(); });
    factory.Register("point_spotlight", []()
                     { return std::make_unique<point_spotlight>(); });
    factory.Register("point_template", []()
                     { return std::make_unique<point_template>(); });
    factory.Register("prop_door_rotating", []()
                     { return std::make_unique<prop_door_rotating>(); });
    factory.Register("prop_dynamic", []()
                     { return std::make_unique<prop_dynamic>(); });
    factory.Register("prop_physics_override", []()
                     { return std::make_unique<prop_physics_override>(); });
    factory.Register("prop_physics", []()
                     { return std::make_unique<prop_physics>(); });
    factory.Register("prop_ragdoll", []()
                     { return std::make_unique<prop_ragdoll>(); });
    factory.Register("shadow_control", []()
                     { return std::make_unique<shadow_control>(); });
    factory.Register("trigger_multiple", []()
                     { return std::make_unique<trigger_multiple>(); });
    factory.Register("weapon_357", []()
                     { return std::make_unique<weapon_357>(); });
    factory.Register("weapon_crowbar", []()
                     { return std::make_unique<weapon_crowbar>(); });
    factory.Register("weapon_frag", []()
                     { return std::make_unique<weapon_frag>(); });
    factory.Register("weapon_physcannon", []()
                     { return std::make_unique<weapon_physcannon>(); });
    factory.Register("weapon_pistol", []()
                     { return std::make_unique<weapon_pistol>(); });
    factory.Register("weapon_smg1", []()
                     { return std::make_unique<weapon_smg1>(); });

    factory.Register("logic_relay", []() { return std::make_unique<logic_relay>(); });
    factory.Register("logic_auto",  []() { return std::make_unique<logic_auto>();  });

    factory.Register("filter_activator_name",  []() { return std::make_unique<filter_activator_name>();  });
    factory.Register("filter_activator_class", []() { return std::make_unique<filter_activator_class>(); });
    factory.Register("env_fire",  []() { return std::make_unique<env_fire>();  });
    factory.Register("env_spark", []() { return std::make_unique<env_spark>(); });
    factory.Register("trigger_once", []() { return std::make_unique<trigger_once>(); });
    factory.Register("env_steam", []() { return std::make_unique<env_steam>(); });
    factory.Register("scripted_sequence", []() { return std::make_unique<scripted_sequence>(); });
    factory.Register("ambient_generic", []() { return std::make_unique<ambient_generic>(); });
    factory.Register("func_brush", []() { return std::make_unique<func_brush>(); });
    factory.Register("logic_timer", []() { return std::make_unique<logic_timer>(); });
    factory.Register("env_firesource", []() { return std::make_unique<env_firesource>(); });
    factory.Register("logic_choreographed_scene", []() { return std::make_unique<logic_choreographed_scene>(); });
    factory.Register("func_door_rotating", [](){ return std::make_unique<func_door_rotating>(); });
    factory.Register("env_microphone", [](){ return std::make_unique<env_microphone>(); });


    factory.Register("light",       []() { return std::make_unique<light>();       });                 
    factory.Register("light_spot",  []() { return std::make_unique<light_spot>();}); 
    factory.Register("light_environment",  []() { return std::make_unique<light_environment>();}); 
    factory.Register("prop_static", []() { return std::make_unique<prop_static>(); });
    factory.Register("prop_generic", []() { return std::make_unique<Entity>(); });
    factory.Register("player", []() { return std::make_unique<Entity>(); });

}

class HL2ServerGame;

struct ServerConsoleData {
    World* world = nullptr;
    IConsole* console = nullptr;
    bool* navDebug = nullptr;
    HL2ServerGame* server = nullptr;
};

class HL2ServerGame : public IServerGame
{
public:

    bool Initialize(EngineContext *ctx) override
    {
        if (!ctx || ctx->abiVersion != RETRO_ENGINE_ABI_VERSION || !ctx->mapLoader)
        {
            std::cerr << "[HL2Server] Invalid EngineContext or ABI version mismatch!\n";
            return false;
        }
        m_ctx = ctx;
        std::cout << "[HL2Server] Initializing...\n";

        m_world = CreateWorld();
        m_world->Init(ctx);

        if (auto *factory = static_cast<EntityFactory *>(m_ctx->entityFactory))
        {
            RegisterServerEntities(*factory);
        }

        m_consoleData = {m_world, m_ctx->console, &m_navDebug, this};

        m_ctx->console->RegisterCommand("pos", [](const char **, int, void *userData)
                                        {
            auto* d = static_cast<ServerConsoleData*>(userData);
            auto& p = d->world->GetPlayer();
            char buf[128];
            std::snprintf(buf, sizeof(buf), "Player pos: %.1f, %.1f, %.1f", p.pos.x, p.pos.y, p.pos.z);
            d->console->Print(buf); }, &m_consoleData);

        m_ctx->console->RegisterCommand("navdebug", [](const char **, int, void *userData)
                                        {
            auto* d = static_cast<ServerConsoleData*>(userData);
            *d->navDebug = !(*d->navDebug);
            d->console->Print(*d->navDebug ? "Nav debug ON" : "Nav debug OFF"); }, &m_consoleData);

        m_ctx->console->RegisterCommand("ent_fire", [](const char** args, int argc, void* userData) {
            auto* d = static_cast<ServerConsoleData*>(userData);
            if (argc < 2) { d->console->Print("usage: ent_fire <target> <input> [param]"); return; }
            std::string target = args[0];
            std::string input  = args[1];
            std::string param  = (argc >= 3) ? args[2] : "";
            auto targets = d->world->ResolveTargets(target, nullptr, nullptr);
            if (targets.empty()) {
                d->console->Print(("ent_fire: no target '" + target + "'").c_str());
                return;
            }
            for (Entity* t : targets) {
                if (t && !t->IsPendingKill())
                    t->AcceptInput(*d->world, input, nullptr, param);
            }
            std::string msg = "ent_fire: " + std::to_string(targets.size()) + " target(s) fired";
            d->console->Print(msg.c_str());
        }, &m_consoleData);

        m_ctx->console->RegisterCommand("ent_list", [](const char** args, int argc, void* userData) {
            auto* d = static_cast<ServerConsoleData*>(userData);
            std::string filter = (argc >= 1) ? args[0] : "";
            int count = 0;
            for (const auto& e : d->world->GetEntities()) {
                if (e->IsPendingKill()) continue;
                const std::string& tn = e->GetTargetname();
                const std::string& cn = e->GetClassname();
                if (!filter.empty() &&
                    tn.find(filter) == std::string::npos &&
                    cn.find(filter) == std::string::npos) continue;
                char buf[256];
                std::snprintf(buf, sizeof(buf), "  [%u] %s  tn='%s'  pos=(%.0f,%.0f,%.0f)",
                    e->GetId(), e->GetClassname().c_str(), tn.c_str(),
                    e->GetPosition().x, e->GetPosition().y, e->GetPosition().z);
                d->console->Print(buf);
                ++count;
                if (count > 100) { d->console->Print("... (truncated)"); break; }
            }
            char buf[64];
            std::snprintf(buf, sizeof(buf), "ent_list: %d entities", count);
            d->console->Print(buf);
        }, &m_consoleData);

        m_ctx->console->RegisterCommand("iodebug", [](const char**, int, void*) {
            World::s_ioDebug = !World::s_ioDebug;
            printf("[Console] iodebug %s\n", World::s_ioDebug ? "ON" : "OFF");
        }, nullptr);

        m_ctx->console->RegisterCommand("map", [](const char** args, int argc, void* userData) {
            auto* d = static_cast<ServerConsoleData*>(userData);
            if (argc < 1 || !args[0] || args[0][0] == '\0') {
                d->console->Print("usage: map <mapname>");
                return;
            }
            if (!d->server->LoadMap(args[0])) {
                std::string err = "map: failed to load '" + std::string(args[0]) + "'";
                d->console->Print(err.c_str());
                return;
            }
            std::string msg = "map: loaded '" + std::string(args[0]) + "'";
            d->console->Print(msg.c_str());
        }, &m_consoleData);

        return true;
    }

    bool LoadMap(const char* mapName) override
    {
        if (!m_ctx || !m_ctx->mapLoader || !m_world)
            return false;

        std::string path = (mapName && mapName[0] != '\0') ? mapName : "d1_town_01";
        std::replace(path.begin(), path.end(), '\\', '/');

        if (path.rfind("maps/", 0) != 0)
            path = "maps/" + path;
        if (path.size() < 4 || path.substr(path.size() - 4) != ".bvh")
            path += ".bvh";

        // Load into a temporary MapData first so a bad map name doesn't destroy the active level
        MapData newMapData;
        std::cout << "[HL2Server] Loading map: " << path << "\n";
        if (!m_ctx->mapLoader->LoadMapBVH(path.c_str(), newMapData))
        {
            std::cerr << "[HL2Server] Failed to load map: " << path << "\n";
            return false;
        }

        // Tear down existing entities and physics bodies
        m_world->Clear();
        m_playerEntity = nullptr;

        if (m_ctx->physics)
        {
            if (m_playerBody != 0)
            {
                m_ctx->physics->DestroyBody(m_playerBody);
                m_playerBody = 0;
            }
            // Re-init physics to remove the previous map's static mesh
            m_ctx->physics->Shutdown();
            m_ctx->physics->Init();
        }

        // Commit new map data and bump version for ClientGame::Render()
        m_mapData = std::move(newMapData);
        m_mapVersion++;

        m_ctx->physics->CreateStaticMesh(
            m_mapData.collisionVerts.data(), m_mapData.cnv,
            m_mapData.collisionIndices.data(), m_mapData.cni);
        m_world->LoadFromMap(m_mapData);

        // Reset player state and spawn at new info_player_start
        PlayerState &player = m_world->GetPlayer();
        player = PlayerState{};
        player.pos = m_world->GetPlayerStartPos();
        player.pos.y += 36.0f;

        float center[3] = {player.pos.x, player.pos.y, player.pos.z};
        float halfExtents[3] = {16.0f, 36.0f, 16.0f};
        m_playerBody = m_ctx->physics->CreateBox(halfExtents, center, 1.0f, 1, nullptr);
        m_world->SetPlayerBodyId(m_playerBody);

        MapData::EntityKV playerRec;
        playerRec.classname = "player";
        playerRec.origin = player.pos;
        EntitySpawnData playerSpawn;
        playerSpawn.record = &playerRec;
        playerSpawn.properties["targetname"] = "!player";
        m_playerEntity = m_world->SpawnEntity<Entity>();
        m_playerEntity->Spawn(*m_world, playerSpawn);
        m_world->SetPlayerEntity(m_playerEntity);

        return true;
    }

    void ServerTick(float dt, const PlayerInputCmd &cmd) override
    {
        if (cmd.consoleOpen) {
            // 暂停玩家/物理，但 I/O 队列要继续跑（否则 ent_fire 的 delay=0 事件永远不触发）
            m_world->Update(dt);
            return;
        }       
        PlayerState &p = m_world->GetPlayer();
        p.camYaw = cmd.yaw;
        p.camPitch = std::clamp(cmd.pitch, -89.0f, 89.0f);

        if (cmd.weaponSelect >= 0 && cmd.weaponSelect <= 2 && cmd.weaponSelect != m_currentWeapon)
        {
            m_currentWeapon = cmd.weaponSelect;
            m_weaponSwitchCooldown = 0.3f;
        }

        bool flashPressed = (cmd.buttons & IN_FLASHLIGHT) != 0;
        if (flashPressed && !m_prevFlashlightBtn) {
            p.flashlightOn = !p.flashlightOn;
            if (m_ctx->audio) {
                float sp[3] = { p.pos.x, p.pos.y, p.pos.z };
                m_ctx->audio->PlaySfxByPath("sound/items/flashlight1.wav", sp, 0.8f, false);
            }
        }
        m_prevFlashlightBtn = flashPressed;

        float yawRad = p.camYaw * 3.14159f / 180.0f;
        float forwardX = std::cos(yawRad);
        float forwardZ = std::sin(yawRad);
        float rightX = -forwardZ;
        float rightZ = forwardX;

        float moveX = forwardX * cmd.forwardMove + rightX * cmd.sideMove;
        float moveZ = forwardZ * cmd.forwardMove + rightZ * cmd.sideMove;
        float len = std::sqrt(moveX * moveX + moveZ * moveZ);
        if (len > 0.001f)
        {
            moveX /= len;
            moveZ /= len;
            p.vel.x = moveX * p.moveSpeed;
            p.vel.z = moveZ * p.moveSpeed;
        }
        else
        {
            p.vel.x = 0.0f;
            p.vel.z = 0.0f;
        }

        if ((cmd.buttons & IN_JUMP) && p.isGrounded)
        {
            p.vel.y = p.jumpSpeed;
            p.isGrounded = false;
        }

        if (m_fireCooldown > 0.0f)
            m_fireCooldown -= dt;
        if (m_weaponSwitchCooldown > 0.0f)
            m_weaponSwitchCooldown -= dt;

        if ((cmd.buttons & IN_FIRE) && m_fireCooldown <= 0.0f && m_weaponSwitchCooldown <= 0.0f)
        {
            m_fireCooldown = 0.15f;
            FireHitscan(p);
            m_fireCount++;
        }

        m_world->UpdatePlayer(dt);
        if (m_playerEntity) {
            m_playerEntity->SetPosition(p.pos);
        }

        m_world->Update(dt);
        m_ctx->physics->Step(dt);


        if (m_world->HasPendingLevelChange())
        {
            std::string nextMap = m_world->ConsumePendingLevelChange();
            LoadMap(nextMap.c_str());
        }


    }

    const MapData *GetLoadedMapData(uint32_t *outMapVersion) const override
    {
        if (outMapVersion)
            *outMapVersion = m_mapVersion;
        return &m_mapData;
    }

    void GetPlayerState(PlayerStatePOD *outPlayer) const override
    {
        if (!outPlayer)
            return;
        PlayerState &p = m_world->GetPlayer();
        glm::vec3 eye = p.GetEyePos();
        glm::vec3 fwd = p.GetForward();
        outPlayer->eyePos[0] = eye.x;
        outPlayer->eyePos[1] = eye.y;
        outPlayer->eyePos[2] = eye.z;
        outPlayer->viewForward[0] = fwd.x;
        outPlayer->viewForward[1] = fwd.y;
        outPlayer->viewForward[2] = fwd.z;
        outPlayer->camYaw = p.camYaw;
        outPlayer->camPitch = p.camPitch;
        outPlayer->health = p.health;
        outPlayer->activeWeapon = m_currentWeapon;
        outPlayer->fireCount = m_fireCount;
        outPlayer->navDebugEnabled = m_navDebug;
        outPlayer->flashlightOn    = p.flashlightOn;
    }

    uint32_t BuildEntitySnapshot(EntityStatePOD* outEntities, uint32_t maxEntities) const override {
        if (!outEntities || maxEntities == 0) return 0;

        std::vector<EntityRenderData> entities;
        m_world->GetRenderEntities(entities);

        uint32_t count = std::min(static_cast<uint32_t>(entities.size()), maxEntities);
        for (uint32_t i = 0; i != count; ++i) {
            const auto& e = entities[i];
            EntityStatePOD& dst = outEntities[i];
            std::memcpy(dst.center, e.center, sizeof(dst.center));
            std::memcpy(dst.halfExtents, e.halfExtents, sizeof(dst.halfExtents));
            dst.yaw = e.yaw;
            dst.color[0] = 1.0f;
            dst.color[1] = 1.0f;
            dst.color[2] = 1.0f;
            dst.entityType = e.entityType;
            dst.animState = e.animState;
            std::strncpy(dst.animName, e.animName, sizeof(dst.animName) - 1);
            dst.animName[sizeof(dst.animName) - 1] = '\0';
            std::strncpy(dst.modelName, e.modelName, sizeof(dst.modelName) - 1);
            dst.modelName[sizeof(dst.modelName) - 1] = '\0';
            for (char* p = dst.modelName; *p != '\0'; ++p) {
                if (*p == '\\') *p = '/';
                else *p = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
            }
        }
        return count;
    }

    uint32_t BuildDebugLines(DebugLine* outLines, uint32_t maxLines) const override {
        if (!m_navDebug || !outLines || maxLines == 0) return 0;
        uint32_t written = 0;
        const auto& nodes = m_world->GetFilteredNavNodes();
        const uint32_t nodeCount = static_cast<uint32_t>(nodes.size());
        for (const auto& node : nodes) {
            for (uint32_t link : node.links) {
                if (link != nodeCount && written != maxLines && !(link >= nodeCount)) {
                    DebugLine& l = outLines[written++];
                    l.a[0] = node.pos.x;       l.a[1] = node.pos.y;       l.a[2] = node.pos.z;
                    l.b[0] = nodes[link].pos.x; l.b[1] = nodes[link].pos.y; l.b[2] = nodes[link].pos.z;
                    l.color[0] = 0.0f;          l.color[1] = 1.0f;          l.color[2] = 0.0f;
                }
            }
        }
        return written;
    }

    uint32_t BuildDynamicLights(DynamicLightPOD* outLights, uint32_t maxLights) const override {
        if (!outLights || maxLights == 0 || !m_world) return 0;
        uint32_t capped = std::min<uint32_t>(maxLights, 16);
        World::DynamicLightData raw[16];
        glm::vec3 eyePos = m_world->GetPlayer().GetEyePos();
        uint32_t count = m_world->CollectDynamicLights(raw, capped, eyePos);
        for (uint32_t i = 0; i < count; ++i) {
            std::memcpy(outLights[i].pos, raw[i].pos, sizeof(raw[i].pos));
            std::memcpy(outLights[i].color, raw[i].color, sizeof(raw[i].color));
            outLights[i].radius = raw[i].radius;
            outLights[i].intensity = raw[i].intensity;
        }
        return count;
    }

    void Shutdown() override
    {
        if (m_world)
        {
            DestroyWorld(m_world);
            m_world = nullptr;
        }
    }

private:
    void FireHitscan(PlayerState &p)
    {
        glm::vec3 eyePos = p.GetEyePos();
        glm::vec3 dir = p.GetForward();
        const auto &data = GetWeaponViewTable().at(m_currentWeapon);
        float soundPos[3] = { eyePos.x, eyePos.y, eyePos.z };
        if (m_ctx->audio) {
            m_ctx->audio->PlaySfxByPath(data.fireSound.c_str(), soundPos, 1.0f, false);
        }

        float o[3] = { eyePos.x, eyePos.y, eyePos.z };
        float d[3] = { dir.x, dir.y, dir.z };
        RaycastResult rr;
        if (m_ctx->physics->Raycast(o, d, 4000.0f, 0x3, m_playerBody, &rr) && rr.hit && rr.bodyId != 0) {
            Entity* hitEntity = m_world->GetEntityFromBody(rr.bodyId);
            if (hitEntity) hitEntity->TakeDamage(*m_world, 25.0f, m_playerEntity, dir * 500.0f);
        }

    }
    EngineContext *m_ctx = nullptr;
    World *m_world = nullptr;
    uint32_t m_playerBody = 0;
    MapData m_mapData;
    uint32_t m_mapVersion = 0;
    int m_currentWeapon = 0;
    float m_fireCooldown = 0.0f;
    float m_weaponSwitchCooldown = 0.0f;
    uint32_t m_fireCount = 0;
    bool m_navDebug = false;
    ServerConsoleData m_consoleData{};
    Entity* m_playerEntity = nullptr;
    bool m_prevFlashlightBtn = false;
};
RETRO_EXTERN_C IServerGame *CreateServerGame(EngineContext *ctx) { return new HL2ServerGame(); }
RETRO_EXTERN_C void DestroyServerGame(IServerGame *game) { delete game; }