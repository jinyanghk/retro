cmake_minimum_required(VERSION 3.16)
project(retro)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(USE_VCPKG "Use vcpkg packages on Windows" OFF)

if(MSVC)
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
    add_compile_options(/W3)
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
    endif()
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
else()
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Wno-attributes)
endif()

find_package(Git QUIET)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(OpenGL REQUIRED)

# ==========================================
# Dependency Lookup & Paths (保持你原来的逻辑)
# ==========================================
if(MSVC)
    set(JOLT_DIR "${CMAKE_SOURCE_DIR}/../JoltPhysics")
    set(JOLT_INCLUDE_DIR "${JOLT_DIR}")
    if(EXISTS "${JOLT_DIR}/Build/Build-MSVC/Release/Jolt.lib")
        set(JOLT_LIBRARY "${JOLT_DIR}/Build/Build-MSVC/Release/Jolt.lib")
    else()
        set(JOLT_LIBRARY "${JOLT_DIR}/Build/Build-MSVC/Jolt.lib")
    endif()

    if(USE_VCPKG)
        message(STATUS "MSVC build: Using vcpkg dependencies")
        find_package(SDL2 CONFIG REQUIRED)
        find_package(glew REQUIRED)
        find_package(glm CONFIG REQUIRED)
        find_package(nlohmann_json CONFIG REQUIRED)
        find_package(assimp CONFIG REQUIRED)
        find_path(STB_INCLUDE_DIR NAMES stb_image.h REQUIRED)
        find_package(OpenAL CONFIG REQUIRED)
        set(SDL2_LIBRARY SDL2::SDL2)
        set(SDL2MAIN_LIBRARY SDL2::SDL2main)
        set(GLEW_LIBRARY GLEW::GLEW)
        set(ASSIMP_LIBRARY assimp::assimp)
        set(OPENAL_LIBRARY OpenAL::OpenAL)
    else()
        message(STATUS "MSVC build: Using local dependencies")
        set(GLM_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../glm")
        set(SDL2_DIR "${CMAKE_SOURCE_DIR}/../SDL2-2.32.10")
        set(SDL2_INCLUDE_DIR "${SDL2_DIR}/include")
        set(SDL2_LIBRARY "${SDL2_DIR}/lib/x64/SDL2.lib")
        set(SDL2MAIN_LIBRARY "${SDL2_DIR}/lib/x64/SDL2main.lib")
        set(GLEW_DIR "${CMAKE_SOURCE_DIR}/../glew-2.3.1")
        set(GLEW_INCLUDE_DIR "${GLEW_DIR}/include")
        set(GLEW_LIBRARY "${GLEW_DIR}/lib/Release/x64/glew32.lib")
        set(STB_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../stb")
        set(NLOHMANN_JSON_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../nlohmann_json")
        set(ASSIMP_DIR "${CMAKE_SOURCE_DIR}/../assimp-6.0.6")
        set(ASSIMP_INCLUDE_DIR "${ASSIMP_DIR}/include")
        set(ASSIMP_LIBRARY "${ASSIMP_DIR}/build/lib/assimp-vc145-mt.lib")
        set(OPENAL_DIR "${CMAKE_SOURCE_DIR}/../openal-soft-1.25.2-bin")
        set(OPENAL_INCLUDE_DIR "${OPENAL_DIR}/include")
        set(OPENAL_LIBRARY "${OPENAL_DIR}/libs/Win64/OpenAL32.lib")
    endif()
else()
    find_package(SDL2 REQUIRED)
    find_package(glm REQUIRED)
    find_package(Jolt REQUIRED)
    find_package(GLEW REQUIRED)
    find_package(nlohmann_json REQUIRED)
    find_package(assimp REQUIRED)
    find_package(OpenAL REQUIRED)
    find_path(STB_INCLUDE_DIR NAMES stb_image.h PATH_SUFFIXES stb REQUIRED)
endif()

# ==========================================
# Git Version (保持原样)
# ==========================================
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} log -1 --format=%h WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} OUTPUT_VARIABLE GIT_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --abbrev-ref HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} OUTPUT_VARIABLE GIT_BRANCH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT GIT_HASH)
    set(GIT_HASH "unknown")
endif()
if(NOT GIT_BRANCH)
    set(GIT_BRANCH "main")
endif()
configure_file(common/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/version.h)


# ---------- engine shader embedding ----------
set(ENGINE_SHADER_DIR ${CMAKE_SOURCE_DIR}/shaders/engine)
set(ENGINE_SHADER_GEN ${CMAKE_CURRENT_BINARY_DIR}/engine_shaders.h)
file(GLOB ENGINE_SHADER_FILES ${ENGINE_SHADER_DIR}/*.vert ${ENGINE_SHADER_DIR}/*.frag)
add_custom_command(
    OUTPUT ${ENGINE_SHADER_GEN}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py ${ENGINE_SHADER_DIR} ${ENGINE_SHADER_GEN}
    DEPENDS ${ENGINE_SHADER_FILES} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py
    COMMENT "Embedding Engine GLSL shaders"
)
add_custom_target(engine_shaders_gen DEPENDS ${ENGINE_SHADER_GEN})

# ---------- editor shader embedding ----------
set(EDITOR_SHADER_DIR ${CMAKE_SOURCE_DIR}/shaders/editor)
set(EDITOR_SHADER_GEN ${CMAKE_CURRENT_BINARY_DIR}/editor_shaders.h)
file(GLOB EDITOR_SHADER_FILES ${EDITOR_SHADER_DIR}/*.vert ${EDITOR_SHADER_DIR}/*.frag)
add_custom_command(
    OUTPUT ${EDITOR_SHADER_GEN}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py ${EDITOR_SHADER_DIR} ${EDITOR_SHADER_GEN}
    DEPENDS ${EDITOR_SHADER_FILES} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py
    COMMENT "Embedding Editor GLSL shaders"
)
add_custom_target(editor_shaders_gen DEPENDS ${EDITOR_SHADER_GEN})


# ==========================================
# 第三方库 (imgui / imguizmo / stb 等)
# ==========================================
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/../imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(imgui PUBLIC ${SDL2_INCLUDE_DIR})
    target_link_libraries(imgui PUBLIC ${SDL2_LIBRARY} OpenGL::GL)
else()
    target_link_libraries(imgui PUBLIC SDL2::SDL2 OpenGL::GL)
endif()

set(IMGUIZMO_DIR ${CMAKE_SOURCE_DIR}/../ImGuizmo/src/)
add_library(imguizmo STATIC
    ${IMGUIZMO_DIR}/ImGuizmo.cpp ${IMGUIZMO_DIR}/GraphEditor.cpp
    ${IMGUIZMO_DIR}/ImCurveEdit.cpp ${IMGUIZMO_DIR}/ImGradient.cpp
    ${IMGUIZMO_DIR}/ImSequencer.cpp ${IMGUIZMO_DIR}/ImVectorEditor.cpp
)
target_include_directories(imguizmo PUBLIC ${IMGUIZMO_DIR} ${IMGUI_DIR})
target_link_libraries(imguizmo PUBLIC imgui)

# ==========================================
# SDK 接口库 (INTERFACE，纯头文件)
# ==========================================
add_library(retro_sdk_public INTERFACE)
target_include_directories(retro_sdk_public INTERFACE sdk/public)

add_library(retro_sdk_game INTERFACE)
target_include_directories(retro_sdk_game INTERFACE sdk/game)
target_link_libraries(retro_sdk_game INTERFACE retro_sdk_public)

# ==========================================
# 新架构 (目标)
# ==========================================

# 1. libplatform.dll
add_library(retro_platform SHARED platform/Platform.cpp)
target_compile_definitions(retro_platform PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_platform PRIVATE retro_sdk_public)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_platform PRIVATE ${SDL2_INCLUDE_DIR})
    target_link_libraries(retro_platform PRIVATE ${SDL2_LIBRARY})
else()
    target_link_libraries(retro_platform PRIVATE SDL2::SDL2)
endif()
set_target_properties(retro_platform PROPERTIES OUTPUT_NAME "libplatform" PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# 2. librenderer.dll
add_library(retro_renderer SHARED 
    renderer/Renderer.cpp
    renderer/ParticleSystem.cpp
    renderer/TextureCache.cpp
    renderer/ModelLoader.cpp
    renderer/ImGuiBackend.cpp
)
add_dependencies(retro_renderer engine_shaders_gen)
target_compile_definitions(retro_renderer PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_renderer PRIVATE retro_sdk_public imgui)
target_include_directories(retro_renderer PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${STB_INCLUDE_DIR})
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_renderer PRIVATE ${SDL2_INCLUDE_DIR} ${GLEW_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${ASSIMP_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro_renderer PRIVATE ${SDL2_LIBRARY} ${GLEW_LIBRARY} ${ASSIMP_LIBRARY} OpenGL::GL)
else()
    target_link_libraries(retro_renderer PRIVATE SDL2::SDL2 GLEW::GLEW assimp::assimp OpenGL::GL glm::glm nlohmann_json::nlohmann_json)
endif()
set_target_properties(retro_renderer PROPERTIES OUTPUT_NAME "librenderer" PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# ---------- retro_compiler ----------
add_executable(retro_compiler
    compiler/main.cpp 
    compiler/JsonParser.cpp 
    compiler/BrushBuilder.cpp
    compiler/LumpPacker.cpp 
    compiler/LightBaker.cpp 
    compiler/NavGridBuilder.cpp
    compiler/NodeGraphBuilder.cpp
)
target_include_directories(retro_compiler PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(retro_compiler PRIVATE retro_sdk_game)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_compiler PRIVATE ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    #target_link_libraries(retro_compiler PRIVATE core geometry assets)
else()
    target_link_libraries(retro_compiler PRIVATE nlohmann_json::nlohmann_json)
endif()
set_target_properties(retro_compiler PROPERTIES OUTPUT_NAME "bvh" PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# 4. libphysics.dll (实现 IPhysics)
add_library(retro_physics SHARED physics/Physics.cpp)
target_compile_definitions(retro_physics PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_physics PRIVATE retro_sdk_public)
if(MSVC)
    target_include_directories(retro_physics PRIVATE ${JOLT_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro_physics PRIVATE ${JOLT_LIBRARY})
    if(USE_VCPKG)
        target_link_libraries(retro_physics PRIVATE glm::glm)
    endif()
    target_compile_definitions(retro_physics PRIVATE
        JPH_DEBUG_RENDERER JPH_FLOATING_POINT_EXCEPTIONS_ENABLED JPH_OBJECT_LAYER_BITS=16
        JPH_OBJECT_STREAM JPH_PROFILE_ENABLED JPH_USE_CPU_COMPUTE
    )
else()
    target_link_libraries(retro_physics PRIVATE glm::glm Jolt::Jolt)
endif()
set_target_properties(retro_physics PROPERTIES OUTPUT_NAME "libphysics" PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# 5. libengine.dll (Audio, FileSystem, Console, MapLoader)
add_library(retro_engine SHARED
    engine/Audio.cpp
    engine/EngineContext.cpp
    engine/FileSystem.cpp
    engine/Console.cpp
    engine/MapLoader.cpp
)
target_compile_definitions(retro_engine PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_engine PRIVATE 
    retro_sdk_public 
    retro_sdk_game 
    retro_physics
    retro_platform 
    retro_renderer
)

if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_engine PRIVATE ${OPENAL_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro_engine PRIVATE ${OPENAL_LIBRARY})
else()
    target_link_libraries(retro_engine PRIVATE OpenAL::OpenAL nlohmann_json::nlohmann_json glm::glm)
endif()
set_target_properties(retro_engine PROPERTIES OUTPUT_NAME "libengine" PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# 6. libbase.dll
add_library(retro_base SHARED
    base/World.cpp
    base/Entity.cpp
    base/WeaponSystem.cpp
    base/AStar.cpp
)
target_compile_definitions(retro_base PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_base PRIVATE retro_sdk_public retro_sdk_game)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_base PRIVATE ${GLM_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR})
    target_link_libraries(retro_base PRIVATE retro_engine)
else()
    target_link_libraries(retro_base PRIVATE glm::glm nlohmann_json::nlohmann_json retro_engine)
endif()
set_target_properties(retro_base PROPERTIES OUTPUT_NAME "libbase" PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# 7. hl2game.dll
add_library(hl2game SHARED
    games/hl2/Game.cpp
    games/hl2/aiscripted_schedule.cpp
    games/hl2/func_door.cpp
    games/hl2/func_physbox.cpp
    games/hl2/game_ragdoll_manager.cpp
    games/hl2/item_ammo_357.cpp
    games/hl2/item_ammo_smg1_grenade.cpp
    games/hl2/item_battery.cpp
    games/hl2/item_healthkit.cpp
    games/hl2/item_item_crate.cpp
    games/hl2/item_suit.cpp
    games/hl2/math_counter.cpp
    games/hl2/npc_bullseye.cpp
    games/hl2/npc_crow.cpp
    games/hl2/npc_enemyfinder.cpp
    games/hl2/npc_headcrab_black.cpp
    games/hl2/npc_headcrab.cpp
    games/hl2/npc_maker.cpp
    games/hl2/npc_monk.cpp
    games/hl2/npc_template_maker.cpp
    games/hl2/npc_zombie_torso.cpp
    games/hl2/npc_zombie.cpp
    games/hl2/point_angularvelocitysensor.cpp
    games/hl2/point_enable_motion_fixup.cpp
    games/hl2/point_spotlight.cpp
    games/hl2/point_template.cpp
    games/hl2/prop_door_rotating.cpp
    games/hl2/prop_dynamic.cpp
    games/hl2/prop_physics_override.cpp
    games/hl2/prop_physics.cpp
    games/hl2/prop_ragdoll.cpp
    games/hl2/shadow_control.cpp
    games/hl2/trigger_multiple.cpp
    games/hl2/weapon_357.cpp
    games/hl2/weapon_crowbar.cpp
    games/hl2/weapon_frag.cpp
    games/hl2/weapon_physcannon.cpp
    games/hl2/weapon_pistol.cpp
    games/hl2/weapon_smg1.cpp
)
target_compile_definitions(hl2game PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(hl2game PRIVATE retro_sdk_public retro_sdk_game retro_base retro_engine)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(hl2game PRIVATE ${GLM_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR})
else()
    target_link_libraries(hl2game PRIVATE glm::glm nlohmann_json::nlohmann_json)
endif()
set_target_properties(hl2game PROPERTIES OUTPUT_NAME "libgame" PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/hl2/bin")

# 8. launcher.exe
add_executable(launcher launcher/main.cpp)
target_link_libraries(launcher PRIVATE retro_sdk_public retro_platform retro_renderer retro_engine retro_base)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(launcher PRIVATE ${SDL2_INCLUDE_DIR} ${GLM_INCLUDE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(launcher PRIVATE ${SDL2_LIBRARY})
else()
    target_link_libraries(launcher PRIVATE SDL2::SDL2 glm::glm)
endif()
set_target_properties(launcher PROPERTIES
    WIN32_EXECUTABLE FALSE  # 必须是 FALSE，强制控制台
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin"
)