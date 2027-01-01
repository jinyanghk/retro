#include "IClientGame.h"
#include "EngineContext.h"
#include "IPlatform.h"
#include "IRenderer.h"
#include "IConsole.h"
#include "RetroAPI.h"
#include "WeaponTable.h"
#include "../shared/light_env_parse.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cstring>
#include <vector>
#include <cmath>

static char ScancodeToChar(uint32_t sc, bool shift) {
    // 数字 1..9 (30..38), 0 (39)
    if (sc >= 30 && sc <= 38) {
        if (!shift) return (char)('1' + (sc - 30));
        static const char shifted[] = "!@#$%^&*(";
        return shifted[sc - 30];
    }
    if (sc == 39) return shift ? ')' : '0';

    // 字母 a..z (4..29)
    if (sc >= 4 && sc <= 29) {
        char c = (char)('a' + (sc - 4));
        return shift ? (char)(c - 'a' + 'A') : c;
    }

    // 符号
    switch (sc) {
        case 44: return ' ';                    // Space
        case 45: return shift ? '_' : '-';      // Minus (underscore!)
        case 46: return shift ? '+' : '=';      // Equals
        case 47: return shift ? '{' : '[';      // LeftBracket
        case 48: return shift ? '}' : ']';      // RightBracket
        case 49: return shift ? '|' : '\\';     // Backslash
        case 51: return shift ? ':' : ';';      // Semicolon
        case 52: return shift ? '"' : '\'';     // Apostrophe
        case 53: return shift ? '~' : '`';      // Grave
        case 54: return shift ? '<' : ',';      // Comma
        case 55: return shift ? '>' : '.';      // Period
        case 56: return shift ? '?' : '/';      // Slash
        default: return 0;
    }
}

class HL2ClientGame : public IClientGame {
public:
    bool Initialize(EngineContext* ctx) override {
        if (!ctx || ctx->abiVersion != RETRO_ENGINE_ABI_VERSION || !ctx->renderer) {
            return false;
        }
        m_ctx = ctx;
        m_ctx->platform->SetRelativeMouse(true);
        return true;
    }

    void OnEvent(const PlatformEvent& e) override {
        // Shift 状态（LeftShift=225, RightShift=229）
        if (e.key == 225 || e.key == 229) {
            m_shiftDown = (e.type == PlatformEvent::KeyDown);
            return;
        }
        if (e.type != PlatformEvent::KeyDown) return;

        if (e.key == 53) { // ~ toggle console
            m_ctx->console->ToggleVisible();
            bool visible = m_ctx->console->IsVisible();
            m_mouseCaptured = !visible;
            m_ctx->platform->SetRelativeMouse(m_mouseCaptured);
            return;
        }

        if (m_ctx->console->IsVisible()) {
            if (e.key == 40) m_ctx->console->SubmitInput();
            else if (e.key == 42) m_ctx->console->BackspaceInput();
            else if (char c = ScancodeToChar(e.key, m_shiftDown)) m_ctx->console->AddInputChar(c);
            return;
        }

        if (e.key == 41) { // ESC
            m_mouseCaptured = !m_mouseCaptured;
            m_ctx->platform->SetRelativeMouse(m_mouseCaptured);
        }
        else if (e.key == 30) m_pendingWeapon = 0;
        else if (e.key == 31) m_pendingWeapon = 1;
        else if (e.key == 32) m_pendingWeapon = 2;
    }

    void SampleInput(float dt, PlayerInputCmd* outCmd) override {
        if (!outCmd) return;

        bool consoleOpen = m_ctx->console->IsVisible();

        float dx = 0.0f, dy = 0.0f;
        m_ctx->platform->GetMouseDelta(&dx, &dy);
        if (!consoleOpen && m_mouseCaptured) {
            m_localYaw += dx * m_mouseSensitivity;
            m_localPitch = std::clamp(m_localPitch - dy * m_mouseSensitivity, -89.0f, 89.0f);
        }

        PlayerInputCmd cmd{};
        cmd.commandNumber = ++m_cmdSeq;
        cmd.dt = dt;
        cmd.yaw = m_localYaw;
        cmd.pitch = m_localPitch;
        cmd.mouseCaptured = m_mouseCaptured;
        cmd.consoleOpen = consoleOpen;
        cmd.weaponSelect = m_pendingWeapon;
        m_pendingWeapon = -1;

        if (!consoleOpen) {
            if (m_ctx->platform->IsKeyDown(26)) cmd.forwardMove += 1.0f; // W
            if (m_ctx->platform->IsKeyDown(22)) cmd.forwardMove -= 1.0f; // S
            if (m_ctx->platform->IsKeyDown(7))  cmd.sideMove    += 1.0f; // D
            if (m_ctx->platform->IsKeyDown(4))  cmd.sideMove    -= 1.0f; // A
            if (m_ctx->platform->IsKeyDown(44)) cmd.buttons |= IN_JUMP;  // space
            if (m_ctx->platform->IsKeyDown(9))  cmd.buttons |= IN_FLASHLIGHT; // F key

            if (m_mouseCaptured && m_ctx->platform->IsMouseButtonDown(1)) {
                cmd.buttons |= IN_FIRE;
            }
        }

        *outCmd = cmd;
    }

    void OnServerSnapshot(const PlayerStatePOD& player,
                          const EntityStatePOD* entities, uint32_t entityCount,
                          const DebugLine* debugLines, uint32_t debugLineCount,
                          const DynamicLightPOD* lights = nullptr, uint32_t lightCount = 0) override {
        if (player.fireCount > m_lastFireCount) {
            m_weaponAnimState = 1;
            m_weaponAnimTimer = 0.25f;
        }
        m_lastFireCount = player.fireCount;
        m_player = player;

        m_navDebugEnabled = player.navDebugEnabled;
        m_flashlightOn    = player.flashlightOn;

        if (entities && entityCount > 0) {
            m_entities.assign(entities, entities + entityCount);
        } else {
            m_entities.clear();
        }

        if (debugLines && debugLineCount > 0) {
            m_debugLines.assign(debugLines, debugLines + debugLineCount);
        } else {
            m_debugLines.clear();
        }

        if (lights && lightCount > 0) {
            m_dynamicLights.assign(lights, lights + lightCount);
        } else {
            m_dynamicLights.clear();
        }
    }

    void ClientTick(float dt) override {
        if (m_weaponAnimTimer > 0.0f) {
            m_weaponAnimTimer -= dt;
            if (m_weaponAnimTimer <= 0.0f) {
                m_weaponAnimState = 0;
            }
        }

        // 粒子更新（每帧）
        if (m_ctx && m_ctx->renderer) {
            m_ctx->renderer->UpdateParticles(dt);
        }
    }

    void Render(const MapData* mapData, uint32_t mapVersion) override {
        // 1. Camera
        glm::vec3 eye(m_player.eyePos[0], m_player.eyePos[1], m_player.eyePos[2]);
        glm::vec3 forward(m_player.viewForward[0], m_player.viewForward[1], m_player.viewForward[2]);
        glm::mat4 view = glm::lookAt(eye, eye + forward, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 proj = glm::perspective(glm::radians(85.0f), 1280.0f / 720.0f, 0.1f, 100000.0f);

        float viewArr[16], projArr[16];
        std::memcpy(viewArr, glm::value_ptr(view), sizeof(viewArr));
        std::memcpy(projArr, glm::value_ptr(proj), sizeof(projArr));
        m_ctx->renderer->SetCamera(viewArr, projArr, m_player.eyePos);

        // 2. Submit map whenever mapVersion changes
        if (mapData && mapVersion != m_submittedMapVersion) {
            std::vector<MapMaterialGroupPOD> groups;
            groups.reserve(mapData->materialGroups.size());
            for (const auto& g : mapData->materialGroups) {
                MapMaterialGroupPOD pod{};
                std::strncpy(pod.name, g.name.c_str(), sizeof(pod.name) - 1);
                for (char* p = pod.name; *p != '\0'; ++p) {
                    if (*p == '\\') *p = '/';
                    else *p = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
                }
                pod.indexOffset = g.indexOffset;
                pod.indexCount = g.indexCount;
                groups.push_back(pod);
            }
            m_ctx->renderer->SubmitMap(
                mapData->verts.data(), mapData->nv,
                mapData->indices.data(), mapData->ni,
                groups.data(), static_cast<uint32_t>(groups.size())
            );

            if (!mapData->skyName.empty()) {
                m_ctx->renderer->SetSkybox(mapData->skyName.c_str());
            }
            
            RebuildStaticProps(*mapData);        
            m_submittedMapVersion = mapVersion;
        }

        // 3. Debug lines
        if (!m_debugLines.empty()) {
            m_ctx->renderer->SubmitDebugLines(m_debugLines.data(), static_cast<uint32_t>(m_debugLines.size()));
        }

        // 3.5. Dynamic lights (prepend player flashlight if active)  <--- INSERT HERE
        std::vector<DynamicLightPOD> frameLights;
        frameLights.reserve(m_dynamicLights.size() + 1);

        if (m_flashlightOn) {
            DynamicLightPOD flash{};
            glm::vec3 spotPos = eye + forward * 10.0f;
            flash.pos[0]    = spotPos.x;
            flash.pos[1]    = spotPos.y;
            flash.pos[2]    = spotPos.z;
            flash.dir[0]    = forward.x;
            flash.dir[1]    = forward.y;
            flash.dir[2]    = forward.z;
            flash.color[0]  = 1.0f;
            flash.color[1]  = 0.96f;
            flash.color[2]  = 0.88f;
            flash.radius    = 900.0f;
            flash.intensity = 2.4f;
            flash.innerCos  = std::cos(glm::radians(13.0f));
            flash.outerCos  = std::cos(glm::radians(25.0f));
            frameLights.push_back(flash);
        }

        for (const auto& l : m_dynamicLights) {
            if (frameLights.size() >= 8) break;
            frameLights.push_back(l);
        }

        m_ctx->renderer->SubmitDynamicLights(
            frameLights.data(),
            static_cast<uint32_t>(frameLights.size()));


        // 4. Entities
        std::vector<GameRenderBoxPOD> boxes;
        boxes.reserve(m_entities.size());
        for (const auto& e : m_entities) {
            GameRenderBoxPOD box{};
            std::memcpy(box.center, e.center, sizeof(box.center));
            std::memcpy(box.halfExtents, e.halfExtents, sizeof(box.halfExtents));
            box.yaw = e.yaw;
            std::memcpy(box.color, e.color, sizeof(box.color));
            box.entityType = e.entityType;
            box.animState = e.animState;
            std::strncpy(box.animName, e.animName, sizeof(box.animName) - 1);
            box.animName[sizeof(box.animName) - 1] = '\0';
            std::strncpy(box.modelName, e.modelName, sizeof(box.modelName) - 1);
            box.modelName[sizeof(box.modelName) - 1] = '\0';
            for (char* p = box.modelName; *p != '\0'; ++p) {
                if (*p == '\\') *p = '/';
                else *p = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
            }
            boxes.push_back(box);
        }

        m_ctx->renderer->SubmitStaticModels(
            m_staticPropItems.data(),
            static_cast<uint32_t>(m_staticPropItems.size()));
        
        if (!boxes.empty()) {
            m_ctx->renderer->SubmitEntities(boxes.data(), static_cast<uint32_t>(boxes.size()));
        }

        // 5. Viewmodel & HUD snapshot
        GameRenderSnapshotPOD snap{};
        const auto& data = GetWeaponViewTable().at(m_player.activeWeapon);
        std::strncpy(snap.weaponModelPath, data.modelPath.c_str(), sizeof(snap.weaponModelPath) - 1);
        for (char* p = snap.weaponModelPath; *p != '\0'; ++p) {
            if (*p == '\\') *p = '/';
            else *p = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
        }
        snap.weaponOffset[0]   = data.offset.x;   snap.weaponOffset[1]   = data.offset.y;   snap.weaponOffset[2]   = data.offset.z;
        snap.weaponRotation[0] = data.rotation.x; snap.weaponRotation[1] = data.rotation.y; snap.weaponRotation[2] = data.rotation.z;
        snap.weaponScale[0]    = data.scale.x;    snap.weaponScale[1]    = data.scale.y;    snap.weaponScale[2]    = data.scale.z;
        snap.weaponAnimState   = m_weaponAnimState;

        m_ctx->renderer->SubmitGameSnapshot(&snap);
        m_ctx->renderer->SetPlayerHealth(m_player.health);


        // 成员: bool m_globalLightInit = false;
        if (!m_globalLightInit && mapData) {
            for (const auto& e : mapData->entities) {
                if (e.classname != "light_environment") continue;
                const auto& props = e.kv.is_object() && e.kv.contains("properties") ? e.kv["properties"] : e.kv;
                glm::vec3 sd, sc, am;
                if (LightEnvParse::ParseGlobalLight(props, sd, sc, am)) {
                    m_ctx->renderer->SetGlobalLight(&sd[0], &sc[0], &am[0]);
                    m_globalLightInit = true;
                    printf("[ClientGame] global light from light_environment\n");
                    break;
                }
            }
        }
    }

    void Shutdown() override {}

private:

    void RebuildStaticProps(const MapData& mapData) {
        m_staticPropPaths.clear();
        m_staticPropItems.clear();
        m_staticPropPaths.reserve(mapData.staticProps.size());
        m_staticPropItems.reserve(mapData.staticProps.size());

        for (const auto& sp : mapData.staticProps) {
            if (sp.model.empty()) continue;

            std::string path = sp.model;
            if (path.size() >= 4 && path.substr(path.size() - 4) == ".mdl") {
                path = path.substr(0, path.size() - 4) + ".gltf";
            }
            m_staticPropPaths.push_back(std::move(path));

            // Source angles: x = pitch, y = yaw, z = roll
            glm::mat4 mat(1.0f);
            mat = glm::translate(mat, sp.origin);
            mat = glm::rotate(mat, glm::radians(sp.angles.y), glm::vec3(0.0f, 1.0f, 0.0f)); // Yaw
            mat = glm::rotate(mat, glm::radians(sp.angles.x), glm::vec3(1.0f, 0.0f, 0.0f)); // Pitch
            mat = glm::rotate(mat, glm::radians(sp.angles.z), glm::vec3(0.0f, 0.0f, 1.0f)); // Roll

            StaticModelDrawItem item{};
            item.modelPath = m_staticPropPaths.back().c_str();
            std::memcpy(item.model, glm::value_ptr(mat), sizeof(item.model));
            m_staticPropItems.push_back(item);
        }
    }


    EngineContext* m_ctx = nullptr;
    PlayerStatePOD m_player{};
    std::vector<EntityStatePOD> m_entities;
    std::vector<DebugLine> m_debugLines;
    uint32_t m_submittedMapVersion = 0;

    uint32_t m_cmdSeq = 0;
    float m_localYaw = 0.0f;
    float m_localPitch = 0.0f;
    float m_mouseSensitivity = 0.15f;
    bool m_mouseCaptured = true;
    int32_t m_pendingWeapon = -1;

    uint32_t m_lastFireCount = 0;
    int m_weaponAnimState = 0;
    float m_weaponAnimTimer = 0.0f;

    bool m_shiftDown = false;
    std::vector<DynamicLightPOD> m_dynamicLights;

    std::vector<std::string>         m_staticPropPaths;
    std::vector<StaticModelDrawItem> m_staticPropItems;

    bool m_navDebugEnabled = false;
    bool m_flashlightOn = false;

    bool m_globalLightInit = false;
};

RETRO_EXTERN_C IClientGame* CreateClientGame(EngineContext* ctx) { return new HL2ClientGame(); }
RETRO_EXTERN_C void DestroyClientGame(IClientGame* game) { delete game; }