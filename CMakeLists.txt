cmake_minimum_required(VERSION 3.16)
project(retro)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(USE_VCPKG "Use vcpkg packages on Windows (for GitHub Actions CI)" OFF)
if(APPLE)
    option(ENABLE_OPENVR "Enable OpenVR support" OFF)
else()
    option(ENABLE_OPENVR "Enable OpenVR support" ON)
endif()
set(OPENVR_ROOT "" CACHE PATH "Optional path to prebuilt ValveSoftware/openvr repository")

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

# Suppress DLL export attribute redefinition warnings on MSYS2 / MinGW-w64
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Wno-attributes)
endif()

find_package(Git QUIET)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(OpenGL REQUIRED)

# ==========================================
# Dependency Lookup & Paths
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
        message(STATUS "MSVC build: Using vcpkg dependencies for CI")
        find_package(SDL2 CONFIG REQUIRED)
        find_package(glew REQUIRED)
        find_package(glm CONFIG REQUIRED)
        find_package(nlohmann_json CONFIG REQUIRED)
        find_package(assimp CONFIG REQUIRED)
        find_path(STB_INCLUDE_DIR NAMES stb_image.h REQUIRED)
        find_package(OpenAL CONFIG REQUIRED)
        if(ENABLE_OPENVR)
            if(OPENVR_ROOT)
                set(OPENVR_INCLUDE_DIR "${OPENVR_ROOT}/headers")
                set(OPENVR_LIBRARY "${OPENVR_ROOT}/lib/win64/openvr_api.lib")
                set(OPENVR_DLL "${OPENVR_ROOT}/bin/win64/openvr_api.dll")
            else()
                find_path(OPENVR_INCLUDE_DIR NAMES openvr.h PATH_SUFFIXES openvr REQUIRED)
                find_library(OPENVR_LIBRARY NAMES openvr_api REQUIRED)
            endif()
        endif()

        set(SDL2_LIBRARY SDL2::SDL2)
        set(SDL2MAIN_LIBRARY SDL2::SDL2main)
        set(GLEW_LIBRARY GLEW::GLEW)
        set(ASSIMP_LIBRARY assimp::assimp)
        set(OPENAL_LIBRARY OpenAL::OpenAL)
    else()
        message(STATUS "MSVC build: Using local dependencies from Desktop")

        # 1. glm (header-only)
        set(GLM_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../glm")

        # 2. SDL2
        set(SDL2_DIR "${CMAKE_SOURCE_DIR}/../SDL2-2.32.10")
        set(SDL2_INCLUDE_DIR "${SDL2_DIR}/include")
        set(SDL2_LIBRARY "${SDL2_DIR}/lib/x64/SDL2.lib")
        set(SDL2MAIN_LIBRARY "${SDL2_DIR}/lib/x64/SDL2main.lib")

        # 3. GLEW
        set(GLEW_DIR "${CMAKE_SOURCE_DIR}/../glew-2.3.1")
        set(GLEW_INCLUDE_DIR "${GLEW_DIR}/include")
        set(GLEW_LIBRARY "${GLEW_DIR}/lib/Release/x64/glew32.lib")

        # 4. stb (header-only)
        set(STB_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../stb")

        # 5. nlohmann_json (header-only)
        set(NLOHMANN_JSON_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../nlohmann_json")

        # 6. assimp
        set(ASSIMP_DIR "${CMAKE_SOURCE_DIR}/../assimp-6.0.6")
        set(ASSIMP_INCLUDE_DIR "${ASSIMP_DIR}/include")
        set(ASSIMP_LIBRARY "${ASSIMP_DIR}/build/lib/assimp-vc145-mt.lib")

        # 7. openal
        set(OPENAL_DIR "${CMAKE_SOURCE_DIR}/../openal-soft-1.25.2-bin")
        set(OPENAL_INCLUDE_DIR "${OPENAL_DIR}/include")
        set(OPENAL_LIBRARY "${OPENAL_DIR}/libs/Win64/OpenAL32.lib")

        # 8. openvr
        if(ENABLE_OPENVR)
            if(NOT OPENVR_ROOT)
                set(OPENVR_ROOT "${CMAKE_SOURCE_DIR}/../openvr")
            endif()
            set(OPENVR_INCLUDE_DIR "${OPENVR_ROOT}/headers")
            set(OPENVR_LIBRARY "${OPENVR_ROOT}/lib/win64/openvr_api.lib")
            set(OPENVR_DLL "${OPENVR_ROOT}/bin/win64/openvr_api.dll")
        endif()
    endif()
else()
    find_package(SDL2 REQUIRED)
    find_package(glm REQUIRED)
    find_package(Jolt REQUIRED)
    find_package(GLEW REQUIRED)
    find_package(nlohmann_json REQUIRED)
    find_package(assimp REQUIRED)
    find_package(OpenAL REQUIRED)
    find_path(STB_INCLUDE_DIR NAMES stb_image.h
        #HINTS "${CMAKE_SOURCE_DIR}/../stb"
        PATH_SUFFIXES stb
        REQUIRED
    )
    if(ENABLE_OPENVR)
        find_path(OPENVR_INCLUDE_DIR NAMES openvr.h
            PATH_SUFFIXES openvr
            REQUIRED
        )
        find_library(OPENVR_LIBRARY NAMES openvr_api REQUIRED)
    endif()
endif()

# ---------- GIT ----------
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
configure_file(src/common/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/version.h)

# ---------- ImGui ----------
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/../imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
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

# ---------- ImGuizmo ----------
set(IMGUIZMO_DIR ${CMAKE_SOURCE_DIR}/../ImGuizmo/src/)
add_library(imguizmo STATIC
    ${IMGUIZMO_DIR}/ImGuizmo.cpp
    ${IMGUIZMO_DIR}/GraphEditor.cpp
    ${IMGUIZMO_DIR}/ImCurveEdit.cpp
    ${IMGUIZMO_DIR}/ImGradient.cpp
    ${IMGUIZMO_DIR}/ImSequencer.cpp
    ${IMGUIZMO_DIR}/ImVectorEditor.cpp
)
target_include_directories(imguizmo PUBLIC ${IMGUIZMO_DIR} ${IMGUI_DIR})
target_link_libraries(imguizmo PUBLIC imgui)

# ==========================================
# core
# ==========================================
add_library(core SHARED src/core/Log.cpp)
target_compile_definitions(core PRIVATE CORE_EXPORTS)
target_include_directories(core PUBLIC src/common)

# ==========================================
# geometry
# ==========================================
add_library(geometry SHARED src/geometry/BVH.cpp)
target_compile_definitions(geometry PRIVATE GEOMETRY_EXPORTS)
target_include_directories(geometry PUBLIC src/geometry src/common)

if(MSVC AND NOT USE_VCPKG)
    target_include_directories(geometry PUBLIC ${GLM_INCLUDE_DIR})
    target_link_libraries(geometry PUBLIC core)
else()
    target_link_libraries(geometry PUBLIC core glm::glm)
endif()

# ==========================================
# physics
# flags need to match:
# JoltPhysics\Build\Build-MSVC\CMakeFiles\Jolt.dir\flags.make
# ==========================================
add_library(physics SHARED src/physics/Physics.cpp)
target_compile_definitions(physics PRIVATE PHYSICS_EXPORTS)
target_include_directories(physics PUBLIC src/common src/geometry)

if(MSVC)
    target_include_directories(physics PUBLIC ${JOLT_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(physics PUBLIC core geometry ${JOLT_LIBRARY})
    if(USE_VCPKG)
        target_link_libraries(physics PUBLIC glm::glm)
    endif()
    target_compile_definitions(physics PRIVATE
        JPH_DEBUG_RENDERER
        JPH_FLOATING_POINT_EXCEPTIONS_ENABLED
        JPH_OBJECT_LAYER_BITS=16
        JPH_OBJECT_STREAM
        JPH_PROFILE_ENABLED
        JPH_USE_CPU_COMPUTE
    )
else()
    target_link_libraries(physics PUBLIC core geometry glm::glm Jolt::Jolt)
endif()

# ==========================================
# assets
# ==========================================
add_library(assets SHARED
    src/assets/FileSystem.cpp
    src/assets/TextureCache.cpp
    src/assets/MapLoader.cpp
    src/assets/Audio.cpp
    src/assets/ModelLoader.cpp
)
target_compile_definitions(assets PRIVATE ASSET_EXPORTS)
target_include_directories(assets PUBLIC src/assets src/common src/physics ${STB_INCLUDE_DIR})

if(MSVC AND NOT USE_VCPKG)
    target_include_directories(assets PUBLIC ${GLEW_INCLUDE_DIR} ${SDL2_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${ASSIMP_INCLUDE_DIR} ${GLM_INCLUDE_DIR} ${OPENAL_INCLUDE_DIR})
    target_link_libraries(assets PUBLIC core ${GLEW_LIBRARY} ${SDL2_LIBRARY} ${ASSIMP_LIBRARY} ${OPENAL_LIBRARY} OpenGL::GL)
elseif(MSVC AND USE_VCPKG)
    target_link_libraries(assets PUBLIC core GLEW::GLEW nlohmann_json::nlohmann_json SDL2::SDL2 glm::glm assimp::assimp OpenAL::OpenAL OpenGL::GL)
else()
    target_link_libraries(assets PUBLIC core GLEW::GLEW nlohmann_json::nlohmann_json SDL2::SDL2 OpenAL::OpenAL assimp::assimp)
endif()

# ---------- shader embedding ----------
set(SHADER_DIR ${CMAKE_SOURCE_DIR}/src/shaders)
set(SHADER_GEN ${CMAKE_CURRENT_BINARY_DIR}/shaders_generated.h)
file(GLOB SHADER_FILES ${SHADER_DIR}/*.vert ${SHADER_DIR}/*.frag)
add_custom_command(
    OUTPUT ${SHADER_GEN}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py ${SHADER_DIR} ${SHADER_GEN}
    DEPENDS ${SHADER_FILES} ${CMAKE_SOURCE_DIR}/tools/embed_shaders.py
    COMMENT "Embedding GLSL shaders"
)
add_custom_target(shaders_gen DEPENDS ${SHADER_GEN})

# ---------- editor ----------
add_executable(editor
    src/editor/Main.cpp src/editor/Globals.cpp src/editor/Brush.cpp
    src/editor/Entity.cpp src/editor/UndoStack.cpp src/editor/Layout.cpp
    src/editor/Property.cpp src/editor/Material.cpp
    src/editor/View2D.cpp src/editor/MapIO.cpp src/editor/Menu.cpp
    src/editor/GL.cpp src/editor/Picking.cpp src/editor/Gizmo.cpp
    src/editor/Viewport.cpp src/editor/Input.cpp
    src/editor/Common.cpp src/editor/Scene.cpp src/editor/Graph.cpp
)
add_dependencies(editor shaders_gen)
add_custom_command(TARGET editor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/misc/halflife2.json $<TARGET_FILE_DIR:editor>/editor.json
)
target_include_directories(editor PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR} src/core)

if(MSVC AND NOT USE_VCPKG)
    target_include_directories(editor PRIVATE ${SDL2_INCLUDE_DIR} ${GLEW_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(editor PRIVATE imgui imguizmo ${SDL2MAIN_LIBRARY} ${SDL2_LIBRARY} ${GLEW_LIBRARY} OpenGL::GL core geometry assets)
else()
    target_link_libraries(editor PRIVATE imgui imguizmo SDL2::SDL2main SDL2::SDL2 glm::glm GLEW::GLEW OpenGL::GL nlohmann_json::nlohmann_json core geometry assets)
endif()

# ---------- bvh (map) ----------
add_executable(bvh
src/map/main.cpp src/map/JsonParser.cpp src/map/BrushBuilder.cpp
src/map/LumpPacker.cpp src/map/LightBaker.cpp src/map/NavGridBuilder.cpp
src/map/NodeGraphBuilder.cpp
)
target_include_directories(bvh PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_BINARY_DIR})
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(bvh PRIVATE ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(bvh PRIVATE core geometry assets)
else()
    target_link_libraries(bvh PRIVATE nlohmann_json::nlohmann_json core geometry assets)
endif()

#==========================================
# game
#==========================================

add_library(game SHARED
    src/game/Level.cpp
    src/game/Player.cpp
    src/game/Weapon.cpp
    src/game/AStar.cpp
    src/game/Entity.cpp
    src/game/World.cpp
    src/game/entities/aiscripted_schedule.cpp
    src/game/entities/func_door.cpp
    src/game/entities/func_physbox.cpp
    src/game/entities/game_ragdoll_manager.cpp
    src/game/entities/item_ammo_357.cpp
    src/game/entities/item_ammo_smg1_grenade.cpp
    src/game/entities/item_battery.cpp
    src/game/entities/item_healthkit.cpp
    src/game/entities/item_item_crate.cpp
    src/game/entities/item_suit.cpp
    src/game/entities/math_counter.cpp
    src/game/entities/npc_bullseye.cpp
    src/game/entities/npc_crow.cpp
    src/game/entities/npc_enemyfinder.cpp
    src/game/entities/npc_headcrab_black.cpp
    src/game/entities/npc_headcrab.cpp
    src/game/entities/npc_maker.cpp
    src/game/entities/npc_monk.cpp
    src/game/entities/npc_template_maker.cpp
    src/game/entities/npc_zombie_torso.cpp
    src/game/entities/npc_zombie.cpp
    src/game/entities/point_angularvelocitysensor.cpp
    src/game/entities/point_enable_motion_fixup.cpp
    src/game/entities/point_spotlight.cpp
    src/game/entities/point_template.cpp
    src/game/entities/prop_door_rotating.cpp
    src/game/entities/prop_dynamic.cpp
    src/game/entities/prop_physics_override.cpp
    src/game/entities/prop_physics.cpp
    src/game/entities/prop_ragdoll.cpp
    src/game/entities/shadow_control.cpp
    src/game/entities/trigger_multiple.cpp
    src/game/entities/weapon_357.cpp
    src/game/entities/weapon_crowbar.cpp
    src/game/entities/weapon_frag.cpp
    src/game/entities/weapon_physcannon.cpp
    src/game/entities/weapon_pistol.cpp
    src/game/entities/weapon_smg1.cpp
)
target_compile_definitions(game PRIVATE GAME_EXPORTS)
target_include_directories(game PUBLIC src/game src/common src/physics ${CMAKE_CURRENT_BINARY_DIR})
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(game PUBLIC ${JOLT_INCLUDE_DIR} ${SDL2_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(game PUBLIC core geometry physics assets imgui ${SDL2_LIBRARY})
else()
    target_link_libraries(game PUBLIC core geometry physics assets imgui glm::glm SDL2::SDL2 nlohmann_json::nlohmann_json)
endif()

#---------- retro ----------

add_executable(retro 
    src/retro/main.cpp 
    src/retro/Render.cpp 
    src/retro/Console.cpp
    src/retro/ParticleSystem.cpp
)
add_dependencies(retro shaders_gen)
target_include_directories(retro PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/common src/physics ${CMAKE_CURRENT_BINARY_DIR})
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro PRIVATE ${SDL2_INCLUDE_DIR} ${GLEW_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro PRIVATE imgui imguizmo ${SDL2MAIN_LIBRARY} ${SDL2_LIBRARY} ${GLEW_LIBRARY} OpenGL::GL core geometry assets game)
    if(ENABLE_OPENVR)
        target_include_directories(retro PRIVATE ${OPENVR_INCLUDE_DIR})
        target_compile_definitions(retro PRIVATE ENABLE_OPENVR)
        target_link_libraries(retro PRIVATE ${OPENVR_LIBRARY})
    endif()
else()
    target_link_libraries(retro PRIVATE game imgui SDL2::SDL2main SDL2::SDL2 GLEW::GLEW OpenGL::GL)
    if(ENABLE_OPENVR)
        target_include_directories(retro PRIVATE ${OPENVR_INCLUDE_DIR})
        target_compile_definitions(retro PRIVATE ENABLE_OPENVR)
        target_link_libraries(retro PRIVATE ${OPENVR_LIBRARY})
    endif()
endif()
