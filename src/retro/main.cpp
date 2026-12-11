#include "Common.h"
#include "GameTypes.h"
#include "MapLoader.h"
#include "Physics.h"
#include "Player.h"
#include "Level.h"
#include "Audio.h"
#include "Render.h"
#include "FileSystem.h"
#include "Console.h"
#include "ParticleSystem.h"

#ifdef ENABLE_OPENVR
#include <openvr.h>
#endif

static float main_scale = 1.0f;

void MyTerminate() {
    printf("[CRASH] Unhandled exception, terminating.\n");
    fflush(stdout);
    std::abort();
}

int main(int argc, char* argv[]) {
    std::cout << "branch: " << Version::GIT_BRANCH
                << ", commit: " << Version::GIT_HASH << ", "
                << Version::CMAKE_BUILD_TYPE << std::endl;

    std::set_terminate(MyTerminate);

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "+map") == 0 && i + 1 < argc) {
            currentMap = argv[++i];
        }
    }

    FileSystem::Init(".");
#ifdef _WIN32
    ::SetProcessDPIAware();
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    int scrW = 1280;
    int scrH = 720;
    SDL_Window* window = SDL_CreateWindow("Retro Engine", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          scrW, scrH, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        return 1;
    }                                          
    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1);

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        std::cerr << "glewInit failed\n";
        return 1;
    }
    glEnable(GL_DEPTH_TEST);

#ifdef ENABLE_OPENVR
    vr::EVRInitError vrErr = vr::VRInitError_None;
    vr::IVRSystem* vrSystem = vr::VR_Init(&vrErr, vr::VRApplication_Scene);
    if (vrErr != vr::VRInitError_None) {
        vrSystem = nullptr;
        std::cout << "[OpenVR] Init skipped: " << vr::VR_GetVRInitErrorAsEnglishDescription(vrErr) << "\n";
    } else {
        std::cout << "[OpenVR] Initialized successfully.\n";
    }
#endif

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    main_scale = ImGui_ImplSDL2_GetContentScaleForDisplay(0);
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(main_scale);
    style.FontScaleDpi = main_scale;    
    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init("#version 330");

    MapData mapData;
    if (!LoadMap((currentMap+".bvh").c_str(), mapData)) return 1;

    RenderAssets render;
    InitRender(render, mapData);

    InitPhysics();
    CreateStaticMesh(mapData.GetCollisionMeshView());
    printf("[Main] Static mesh: cnv=%u, cni=%u (indices %%3=%u)\n",
        mapData.cnv, mapData.cni, mapData.cni % 3);

    PlayerState player;

    // 👈 第二步：先创建物理刚体
    JPH::BodyID player_body = CreatePlayerBody(player.pos.x, player.pos.y, player.pos.z);

    // 👈 第三步：最后再加载 World（生成实体），World 不会再覆盖你的出生点
    InitLevel(mapData, player);

    bool running = true;
    bool mouseCaptured = true;

    AudioAssets audio;
    InitAudio(audio);

    // 注册控制台系统
    Console::Instance().RegisterCVar("sv_gravity", "9.8", "World gravity");
    Console::Instance().RegisterCVar("fov", "85", "Field of view");

    // 1. 穿墙飞行（调试地图、找模型位置的神器）
    Console::Instance().RegisterCommand("noclip", "Toggle noclip flying", [&](const std::vector<std::string>& args) {
        static bool noclip = false;
        noclip = !noclip;
        Console::Instance().Log(noclip ? "Noclip ON" : "Noclip OFF");
        // 注意：你需要在 UpdatePlayer 里加个判断，如果 noclip 开启就不受重力影响，且按空格/Shift 能上下飞。
    });

    // 2. 在脚下刷实体（以后测试各种 npc 和 prop 就靠它）
    Console::Instance().RegisterCommand("give", "Spawn an entity", [&](const std::vector<std::string>& args) {
        if (args.empty()) return;
        Console::Instance().Log("Trying to spawn: " + args[0]);
        // 逻辑上你可以调用 EntityFactory::Instance().Create(args[0])，然后把位置设在 player.pos 前面一点。
    });

    // 3. 加满血和弹药（你已经写了）
    Console::Instance().RegisterCommand("impulse", "Give health/ammo", [&](const std::vector<std::string>& args) {
        if (!args.empty() && args[0] == "101") {
            player.health = 100.0f;
            Console::Instance().Log("Health and ammo restored.");
        }
    });

    Console::Instance().RegisterCommand("map", "Load a map", [](const std::vector<std::string>& args) {
        if (!args.empty()) {
            // 由于我们当前不支持热重载地图，这里先做个日志
            Console::Instance().Log("Map change requested to: " + args[0] + " (not implemented yet)");
            // 未来这里调用你的地图切换逻辑
        }
    });    

    SDL_SetRelativeMouseMode(SDL_TRUE);

    Uint64 lastCounter = SDL_GetPerformanceCounter();
    const Uint64 freq = SDL_GetPerformanceFrequency();

    while (running) {
        Uint64 now = SDL_GetPerformanceCounter();
        float deltaTime = (float)(now - lastCounter) / (float)freq;
        lastCounter = now;
        if (deltaTime > 0.05f) deltaTime = 0.05f;

        LevelInput levelInput{};
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            // 👈 核心修复 1：在 ImGui 之前拦截 ~ 键
            if (event.type == SDL_KEYDOWN && !event.key.repeat && event.key.keysym.scancode == SDL_SCANCODE_GRAVE) {
                Console::Instance().ToggleVisible();
                if (Console::Instance().IsVisible()) {
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                } else {
                    SDL_SetRelativeMouseMode(mouseCaptured ? SDL_TRUE : SDL_FALSE);
                }
            }

            ImGui_ImplSDL2_ProcessEvent(&event);

            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_RESIZED) {
                scrW = event.window.data1;
                scrH = event.window.data2;
            } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                SDL_Scancode sc = event.key.keysym.scancode;
                
                // 👈 核心修复 2：控制台打开时，不处理游戏按键事件
                if (!Console::Instance().IsVisible()) {
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        mouseCaptured = !mouseCaptured;
                        SDL_SetRelativeMouseMode(mouseCaptured ? SDL_TRUE : SDL_FALSE);
                    } else if (sc == SDL_SCANCODE_1) {
                        levelInput.switchWeaponSlot = 0; // Pistol
                    } else if (sc == SDL_SCANCODE_2) {
                        levelInput.switchWeaponSlot = 1; // Shotgun
                    } else if (sc == SDL_SCANCODE_3) {
                        levelInput.switchWeaponSlot = 2; // Gravity Gun
                    } else if (sc == SDL_SCANCODE_E) {
                        levelInput.useJustPressed = true;
                    } else if (sc == SDL_SCANCODE_F) {
                        // 在玩家前方 200 单位处生成火花
                        glm::vec3 spawnPos = player.GetEyePos() + player.GetForward() * 200.0f;
                        ParticleSystem::Instance().SpawnSpark(spawnPos, 50);                        
                    } else if (sc == SDL_SCANCODE_R) {
                        player.health = 100.0f;
                        player.pos = GetLevelStartPos() + glm::vec3(0.0f, 36.0f, 0.0f);
                        player.camYaw = 0.0f;
                        player.vel = glm::vec3(0.0f);
                        if (!player_body.IsInvalid()) {
                            MoveKinematicBody(player_body, player.pos.x, player.pos.y, player.pos.z);
                        }
                    }
                }
            } else if (event.type == SDL_MOUSEBUTTONDOWN && mouseCaptured) {
                // 控制台打开时，不处理鼠标点击
                if (!Console::Instance().IsVisible()) {
                    if (event.button.button == SDL_BUTTON_LEFT) {
                        levelInput.primaryJustPressed = true;
                    } else if (event.button.button == SDL_BUTTON_RIGHT) {
                        levelInput.secondaryJustPressed = true;
                    }
                }
            } else if (event.type == SDL_MOUSEMOTION && mouseCaptured) {
                // 控制台打开时，鼠标不控制视角
                if (!Console::Instance().IsVisible()) {
                    player.camYaw += event.motion.xrel * player.mouseSensitivity;
                    player.camPitch -= event.motion.yrel * player.mouseSensitivity;
                    if (player.camPitch > 89.0f) player.camPitch = 89.0f;
                    if (player.camPitch < -89.0f) player.camPitch = -89.0f;
                }
            }
        }

        // 👈 核心修复 3：集中判断控制台状态，所有轮询输入一网打尽
        bool consoleOpen = Console::Instance().IsVisible();

        Uint32 mouseButtons = SDL_GetMouseState(nullptr, nullptr);
        levelInput.primaryDown = mouseCaptured && !consoleOpen && ((mouseButtons & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0);

        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        glm::vec3 wishDir(0.0f);
        if (mouseCaptured && !consoleOpen) {
            float yawRad = glm::radians(player.camYaw);
            glm::vec3 forward(std::cos(yawRad), 0.0f, std::sin(yawRad));
            glm::vec3 right(-forward.z, 0.0f, forward.x);

            if (keys[SDL_SCANCODE_W]) wishDir += forward;
            if (keys[SDL_SCANCODE_S]) wishDir -= forward;
            if (keys[SDL_SCANCODE_D]) wishDir += right;
            if (keys[SDL_SCANCODE_A]) wishDir -= right;
            
            // 👈 核心修复 4：Space 跳跃也被拦截
            if (keys[SDL_SCANCODE_SPACE] && player.isGrounded) {
                player.vel.y = player.jumpSpeed;
                player.isGrounded = false;
            }
        }
        
        if (glm::length(wishDir) > 0.001f) {
            wishDir = glm::normalize(wishDir);
            player.vel.x = wishDir.x * player.moveSpeed;
            player.vel.z = wishDir.z * player.moveSpeed;
        } else {
            player.vel.x = 0.0f;
            player.vel.z = 0.0f;
        }

        // 如果控制台开启，强制清空所有游戏输入事件
        if (consoleOpen) {
            levelInput = LevelInput{}; 
        }

        UpdatePlayer(player, deltaTime, player_body);
        UpdateListener(player.GetEyePos(), player.GetForward(), glm::vec3(0, 1, 0));
       
        float prevHp = player.health;
        UpdateLevel(player, levelInput, deltaTime);
        if (player.health < prevHp) {
            player.damageTimer = 0.2f;
            player.shakeAmount = 4.0f;
            player.shakeTimer = 0.25f;
        }
        if (player.health <= 0.0f) {
            player.health = 100.0f;
            player.pos = GetLevelStartPos() + glm::vec3(0.0f, 36.0f, 0.0f);
            player.camYaw = 0.0f;
            player.vel = glm::vec3(0.0f);
            
            if (!player_body.IsInvalid()) {
                MoveKinematicBody(player_body, player.pos.x, player.pos.y, player.pos.z);
            }
        }

        UpdatePhysics(deltaTime);

        ParticleSystem::Instance().Update(deltaTime);

        if (player.damageTimer > 0.0f) player.damageTimer -= deltaTime;
        if (player.shakeTimer > 0.0f) {
            player.shakeTimer -= deltaTime;
            if (player.shakeTimer <= 0.0f) player.shakeAmount = 0.0f;
        }

        GameRenderSnapshot snap = GetGameRenderSnapshot();
        RenderFrame(render, player, snap, mapData, scrW, scrH);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // 绘制 HUD
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
        ImGui::Begin("Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar);
        ImGui::Text("Map: %s | Entities: %d", currentMap.c_str(), snap.boxCount);
        ImGui::Text("Pos: (%.1f, %.1f, %.1f) | Grounded: %s", player.pos.x, player.pos.y, player.pos.z, player.isGrounded ? "YES" : "NO");
        const char* weapNames[] = { "Pistol [1]", "Shotgun [2]", "Gravity Gun [3]" };
        int wIdx = (snap.activeWeapon >= 0 && snap.activeWeapon <= 2) ? snap.activeWeapon : 0;
        ImGui::Text("Weapon: %s", weapNames[wIdx]);
        ImGui::End();

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        ImU32 crossColor = snap.holdingObject ? IM_COL32(255, 180, 30, 255) : IM_COL32(50, 255, 50, 255);
        float cx = scrW * 0.5f;
        float cy = scrH * 0.5f;
        drawList->AddLine(ImVec2(cx - 8, cy), ImVec2(cx + 8, cy), crossColor, 2.0f);
        drawList->AddLine(ImVec2(cx, cy - 8), ImVec2(cx, cy + 8), crossColor, 2.0f);

        if (player.damageTimer > 0.0f) {
            int alpha = (int)(player.damageTimer * 150.0f / 0.2f);
            drawList->AddRectFilled(ImVec2(0, 0), ImVec2((float)scrW, (float)scrH), IM_COL32(255, 0, 0, alpha));
        }

        char hpText[32];
        std::snprintf(hpText, sizeof(hpText), "HP: %.0f", player.health);
        drawList->AddText(ImVec2(24.0f, (float)scrH - 42.0f), IM_COL32(255, 220, 50, 255), hpText);

        // Zombie Debug
        ImDrawList* fgDrawList = ImGui::GetForegroundDrawList();
        auto debugZombies = GetZombieDebugInfo();
        if (!debugZombies.empty()) {
            auto WorldToScreen = [&](const glm::vec3& worldPos) {
                glm::mat4 view = glm::lookAt(player.GetEyePos(), player.GetEyePos() + player.GetForward(), glm::vec3(0, 1, 0));
                glm::mat4 proj = glm::perspective(glm::radians(85.0f), (float)scrW / (float)scrH, 0.1f, 100000.0f);
                glm::vec4 clip = proj * view * glm::vec4(worldPos, 1.0f);
                if (clip.w <= 0.0f) return ImVec2(-9999, -9999);
                glm::vec3 ndc = glm::vec3(clip) / clip.w;
                return ImVec2((ndc.x + 1.0f) * 0.5f * scrW, (1.0f - ndc.y) * 0.5f * scrH);
            };

            for (const auto& z : debugZombies) {
                ImVec2 centerScreen = WorldToScreen(z.pos + glm::vec3(0, 72, 0));
                if (centerScreen.x > -1000) {
                    const char* stateText = "IDLE";
                    if (z.state == 1) stateText = "CHASE";
                    if (z.state == 2) stateText = "ATTACK";
                    ImU32 color = (z.state == 1) ? IM_COL32(255, 0, 0, 255) : IM_COL32(255, 255, 0, 255);
                    fgDrawList->AddText(centerScreen, color, stateText);
                }
                if (!z.path.empty()) {
                    for (size_t i = 0; i < z.path.size() - 1; i++) {
                        ImVec2 p1 = WorldToScreen(z.path[i]);
                        ImVec2 p2 = WorldToScreen(z.path[i+1]);
                        if (p1.x > -1000 && p2.x > -1000) {
                            fgDrawList->AddLine(p1, p2, IM_COL32(0, 255, 0, 255), 2.0f);
                        }
                    }
                    ImVec2 targetScreen = WorldToScreen(z.path.front());
                    if (targetScreen.x > -1000) {
                        fgDrawList->AddCircle(targetScreen, 6.0f, IM_COL32(255, 0, 0, 255), 12, 2.0f);
                    }
                }
            }
        }

        Console::Instance().DrawImGui();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

#ifdef ENABLE_OPENVR    
    if (vrSystem) {
        vr::VR_Shutdown();
        vrSystem = nullptr;
    }
#endif

    CleanupLevel();
    DestroyBodySafe(player_body);
    ShutdownRender(render);
    ShutdownPhysics();
    ShutdownAudio(audio);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}