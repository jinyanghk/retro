cmake_minimum_required(VERSION 3.16)
project(retro)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(USE_VCPKG "Use vcpkg packages on Windows" OFF)
option(STEAM_BUILD "Enforce Steam client ownership check on startup" OFF)
option(BUILD_DIRECTX "Build DirectX 11 renderer backend (Windows)" OFF)
option(BUILD_METAL   "Build Metal renderer backend (macOS)" OFF)

# Helper to place outputs in exact directories across both single-config (Ninja/Make) and multi-config (MSVC/Xcode)
function(set_retro_output_dirs target out_dir)
    set_target_properties(${target} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${out_dir}"
        RUNTIME_OUTPUT_DIRECTORY "${out_dir}"
        ARCHIVE_OUTPUT_DIRECTORY "${out_dir}"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${out_dir}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${out_dir}"
        ARCHIVE_OUTPUT_DIRECTORY_RELEASE "${out_dir}"
        LIBRARY_OUTPUT_DIRECTORY_DEBUG "${out_dir}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${out_dir}"
        ARCHIVE_OUTPUT_DIRECTORY_DEBUG "${out_dir}"
    )
endfunction()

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
        message(STATUS "MSVC build: Using vcpkg dependencies")
        find_package(SDL2 CONFIG REQUIRED)
        find_package(glew REQUIRED)
        find_package(glm CONFIG REQUIRED)
        find_package(nlohmann_json CONFIG REQUIRED)
        find_package(assimp CONFIG REQUIRED)
        find_path(STB_INCLUDE_DIR NAMES stb_image.h REQUIRED)
        find_package(OpenAL CONFIG REQUIRED)
        find_package(Vulkan REQUIRED)
        set(SDL2_LIBRARY SDL2::SDL2)
        set(SDL2MAIN_LIBRARY SDL2::SDL2main)
        set(GLEW_LIBRARY GLEW::GLEW)
        set(ASSIMP_LIBRARY assimp::assimp)
        set(OPENAL_LIBRARY OpenAL::OpenAL)
        set(TINYEXR_DIR "${CMAKE_SOURCE_DIR}/../tinyexr")
        set(TINYEXR_INCLUDE_DIR "${TINYEXR_DIR}")        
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
        set(TINYEXR_DIR "${CMAKE_SOURCE_DIR}/../tinyexr")
        set(TINYEXR_INCLUDE_DIR "${TINYEXR_DIR}")

        if(EXISTS "${CMAKE_SOURCE_DIR}/../VulkanSDK")
            set(VULKAN_SDK_DIR "${CMAKE_SOURCE_DIR}/../VulkanSDK")
        elseif(DEFINED ENV{VULKAN_SDK})
            set(VULKAN_SDK_DIR "$ENV{VULKAN_SDK}")
        else()
            set(VULKAN_SDK_DIR "${CMAKE_SOURCE_DIR}/../VulkanSDK")
        endif()
        set(VULKAN_INCLUDE_DIR "${VULKAN_SDK_DIR}/1.4.370.0/Include")
        set(VULKAN_LIBRARY "${VULKAN_SDK_DIR}/1.4.370.0/Lib/vulkan-1.lib")
    endif()
else()
    find_package(SDL2 REQUIRED)
    find_package(glm REQUIRED)
    find_package(Jolt REQUIRED)
    find_package(GLEW REQUIRED)
    find_package(nlohmann_json REQUIRED)
    find_package(assimp REQUIRED)
    find_package(OpenAL REQUIRED)
    find_package(Vulkan REQUIRED)
    find_path(STB_INCLUDE_DIR NAMES stb_image.h PATH_SUFFIXES stb REQUIRED)
    set(TINYEXR_DIR "${CMAKE_SOURCE_DIR}/../tinyexr")
    set(TINYEXR_INCLUDE_DIR "${TINYEXR_DIR}")
endif()

# ==========================================
# Git Version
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
configure_file(misc/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/version.h)

# ==========================================
# Engine & Editor Shader Embedding
# ==========================================
set(ENGINE_SHADER_DIR ${CMAKE_SOURCE_DIR}/renderer_gl/shaders)
set(ENGINE_SHADER_GEN ${CMAKE_CURRENT_BINARY_DIR}/engine_shaders.h)
file(GLOB ENGINE_SHADER_FILES ${ENGINE_SHADER_DIR}/*.vert ${ENGINE_SHADER_DIR}/*.frag)
add_custom_command(
    OUTPUT ${ENGINE_SHADER_GEN}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/misc/embed_shaders.py ${ENGINE_SHADER_DIR} ${ENGINE_SHADER_GEN}
    DEPENDS ${ENGINE_SHADER_FILES} ${CMAKE_SOURCE_DIR}/misc/embed_shaders.py
    COMMENT "Embedding Engine GLSL shaders"
)
add_custom_target(engine_shaders_gen DEPENDS ${ENGINE_SHADER_GEN})

set(EDITOR_SHADER_DIR ${CMAKE_SOURCE_DIR}/editor/shaders)
set(EDITOR_SHADER_GEN ${CMAKE_CURRENT_BINARY_DIR}/editor_shaders.h)
file(GLOB EDITOR_SHADER_FILES ${EDITOR_SHADER_DIR}/*.vert ${EDITOR_SHADER_DIR}/*.frag)
add_custom_command(
    OUTPUT ${EDITOR_SHADER_GEN}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/misc/embed_shaders.py ${EDITOR_SHADER_DIR} ${EDITOR_SHADER_GEN}
    DEPENDS ${EDITOR_SHADER_FILES} ${CMAKE_SOURCE_DIR}/misc/embed_shaders.py
    COMMENT "Embedding Editor GLSL shaders"
)
add_custom_target(editor_shaders_gen DEPENDS ${EDITOR_SHADER_GEN})

# ==========================================
# DX11 HLSL Shader Embedding (only if BUILD_DIRECTX)
# ==========================================
if(BUILD_DIRECTX)
    set(DX11_SHADER_DIR ${CMAKE_SOURCE_DIR}/renderer_dx11/shaders)
    set(DX11_SHADER_GEN ${CMAKE_CURRENT_BINARY_DIR}/dx11_shaders.h)
    file(GLOB DX11_SHADER_FILES ${DX11_SHADER_DIR}/*.hlsl)
    add_custom_command(
        OUTPUT ${DX11_SHADER_GEN}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/misc/embed_shaders.py ${DX11_SHADER_DIR} ${DX11_SHADER_GEN}
        DEPENDS ${DX11_SHADER_FILES} ${CMAKE_SOURCE_DIR}/misc/embed_shaders.py
        COMMENT "Embedding DX11 HLSL shaders"
    )
    add_custom_target(dx11_shaders_gen DEPENDS ${DX11_SHADER_GEN})
endif()

# ==========================================
# Third-Party Libraries (imgui / imguizmo / imgui-node-editor)
# ==========================================
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/../imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
)
if(WIN32)
    target_sources(imgui PRIVATE ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp)
endif()
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(imgui PUBLIC ${SDL2_INCLUDE_DIR} ${VULKAN_INCLUDE_DIR})
    target_link_libraries(imgui PUBLIC ${SDL2_LIBRARY} ${VULKAN_LIBRARY} OpenGL::GL)
else()
    target_link_libraries(imgui PUBLIC SDL2::SDL2 Vulkan::Vulkan OpenGL::GL)
endif()

set(IMGUIZMO_DIR ${CMAKE_SOURCE_DIR}/../ImGuizmo/src/)
add_library(imguizmo STATIC
    ${IMGUIZMO_DIR}/ImGuizmo.cpp 
    #${IMGUIZMO_DIR}/GraphEditor.cpp
    #${IMGUIZMO_DIR}/ImCurveEdit.cpp 
    #${IMGUIZMO_DIR}/ImGradient.cpp
    #${IMGUIZMO_DIR}/ImSequencer.cpp 
    #${IMGUIZMO_DIR}/ImVectorEditor.cpp
)
target_include_directories(imguizmo PUBLIC ${IMGUIZMO_DIR} ${IMGUI_DIR})
target_link_libraries(imguizmo PUBLIC imgui)

set(IMGUI_NODE_EDITOR_DIR ${CMAKE_SOURCE_DIR}/../imgui-node-editor)
add_library(imgui_node_editor STATIC
    ${IMGUI_NODE_EDITOR_DIR}/crude_json.cpp
    ${IMGUI_NODE_EDITOR_DIR}/imgui_canvas.cpp
    ${IMGUI_NODE_EDITOR_DIR}/imgui_node_editor.cpp
    ${IMGUI_NODE_EDITOR_DIR}/imgui_node_editor_api.cpp
)
target_include_directories(imgui_node_editor PUBLIC ${IMGUI_NODE_EDITOR_DIR} ${IMGUI_DIR})
target_link_libraries(imgui_node_editor PUBLIC imgui)

set(TINYEXR_DIR "${CMAKE_SOURCE_DIR}/../tinyexr")
add_library(tinyexr STATIC
    ${TINYEXR_DIR}/tinyexr.cc
    ${TINYEXR_DIR}/deps/miniz/miniz.c
)
target_include_directories(tinyexr PUBLIC
    ${TINYEXR_DIR}
    ${TINYEXR_DIR}/deps/miniz
)
target_compile_definitions(tinyexr PUBLIC TINYEXR_USE_MINIZ=1)

# ==========================================
# SDK Interface Libraries
# ==========================================
add_library(retro_sdk_public INTERFACE)
target_include_directories(retro_sdk_public INTERFACE sdk/public)

add_library(retro_sdk_game INTERFACE)
target_include_directories(retro_sdk_game INTERFACE sdk/game)
target_link_libraries(retro_sdk_game INTERFACE retro_sdk_public)

# ==========================================
# Engine & Game Targets
# ==========================================
set(RETRO_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/bin")
set(HL2_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/hl2/bin")
file(MAKE_DIRECTORY "${RETRO_BIN_DIR}" "${HL2_BIN_DIR}")

# 1. libplatform
add_library(retro_platform SHARED platform/Platform.cpp)
target_compile_definitions(retro_platform PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_platform PRIVATE retro_sdk_public)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_platform PRIVATE ${SDL2_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro_platform PRIVATE ${SDL2_LIBRARY})
else()
    target_link_libraries(retro_platform PRIVATE SDL2::SDL2 glm::glm)
endif()
set_target_properties(retro_platform PROPERTIES OUTPUT_NAME "libplatform" PREFIX "")
set_retro_output_dirs(retro_platform "${RETRO_BIN_DIR}")

# 2. librenderer_gl
add_library(retro_renderer_gl SHARED 
    renderer_gl/Renderer.cpp
    renderer_gl/ParticleSystem.cpp
    renderer_gl/TextureCache.cpp
    renderer_gl/ModelLoader.cpp
    renderer_gl/ImGuiBackend.cpp
)
add_dependencies(retro_renderer_gl engine_shaders_gen)
target_compile_definitions(retro_renderer_gl PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_renderer_gl PRIVATE retro_sdk_public imgui tinyexr)
target_include_directories(retro_renderer_gl PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${STB_INCLUDE_DIR})
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_renderer_gl PRIVATE ${SDL2_INCLUDE_DIR} ${GLEW_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${ASSIMP_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro_renderer_gl PRIVATE ${SDL2_LIBRARY} ${GLEW_LIBRARY} ${ASSIMP_LIBRARY} OpenGL::GL)
else()
    target_link_libraries(retro_renderer_gl PRIVATE SDL2::SDL2 GLEW::GLEW assimp::assimp OpenGL::GL glm::glm nlohmann_json::nlohmann_json)
endif()
set_target_properties(retro_renderer_gl PROPERTIES OUTPUT_NAME "librenderer_gl" PREFIX "")
set_retro_output_dirs(retro_renderer_gl "${RETRO_BIN_DIR}")

# 3.2b Vulkan Renderer DLL (librenderer_vk)
file(GLOB SLANG_SIBLING_BINS "${CMAKE_SOURCE_DIR}/../slang*/bin")
find_program(SLANGC_EXECUTABLE slangc
    HINTS "${CMAKE_SOURCE_DIR}/../slang/bin" ${SLANG_SIBLING_BINS}
    REQUIRED
)

set(VK_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/renderer_vk/shaders")
set(GENERATED_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated_shaders")
file(MAKE_DIRECTORY "${GENERATED_SHADER_DIR}")

set(VK_SLANG_MODULES
    "world"
    "entity"
    "model"
    "particle"
    "skybox"
)

set(VK_SPV_OUTPUTS)
foreach(MOD ${VK_SLANG_MODULES})
    set(SLANG_SRC "${VK_SHADER_DIR}/${MOD}.slang")
    set(VERT_SPV  "${GENERATED_SHADER_DIR}/${MOD}.vert.spv")
    set(FRAG_SPV  "${GENERATED_SHADER_DIR}/${MOD}.frag.spv")

    add_custom_command(
        OUTPUT "${VERT_SPV}" "${FRAG_SPV}"
        COMMAND ${SLANGC_EXECUTABLE} "${SLANG_SRC}" -target spirv -matrix-layout-column-major -entry vertexMain -stage vertex -o "${VERT_SPV}"
        COMMAND ${SLANGC_EXECUTABLE} "${SLANG_SRC}" -target spirv -matrix-layout-column-major -entry fragmentMain -stage fragment -o "${FRAG_SPV}"
        DEPENDS "${SLANG_SRC}"
        COMMENT "Compiling Slang shader ${MOD}.slang -> SPIR-V"
    )
    list(APPEND VK_SPV_OUTPUTS "${VERT_SPV}" "${FRAG_SPV}")
endforeach()

add_custom_target(retro_vk_shaders DEPENDS ${VK_SPV_OUTPUTS})

set(GENERATED_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated_shaders")
file(MAKE_DIRECTORY "${GENERATED_SHADER_DIR}")

function(embed_spv_shader TARGET_NAME SPV_FILE VAR_NAME OUT_HEADER)
    add_custom_command(
        OUTPUT "${OUT_HEADER}"
        COMMAND ${CMAKE_COMMAND}
            -DINPUT_SPV="${SPV_FILE}"
            -DOUTPUT_HEADER="${OUT_HEADER}"
            -DVAR_NAME="${VAR_NAME}"
            -P "${CMAKE_SOURCE_DIR}/cmake/EmbedShaders.cmake"
        DEPENDS "${SPV_FILE}" "${CMAKE_SOURCE_DIR}/cmake/EmbedShaders.cmake"
        COMMENT "Embedding SPIR-V shader ${VAR_NAME}"
    )
    target_sources(${TARGET_NAME} PRIVATE "${OUT_HEADER}")
endfunction()


add_library(retro_renderer_vk SHARED
    renderer_vk/VkRenderer.cpp
    renderer_vk/VkTextureCache.cpp
    renderer_vk/VkModelCache.cpp
)

embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/world.vert.spv"  "kWorldVertSpv"  "${GENERATED_SHADER_DIR}/world_vert_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/world.frag.spv"  "kWorldFragSpv"  "${GENERATED_SHADER_DIR}/world_frag_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/entity.vert.spv" "kEntityVertSpv" "${GENERATED_SHADER_DIR}/entity_vert_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/entity.frag.spv" "kEntityFragSpv" "${GENERATED_SHADER_DIR}/entity_frag_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/model.vert.spv"  "kModelVertSpv"  "${GENERATED_SHADER_DIR}/model_vert_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/model.frag.spv"  "kModelFragSpv"  "${GENERATED_SHADER_DIR}/model_frag_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/particle.vert.spv" "kParticleVertSpv" "${GENERATED_SHADER_DIR}/particle_vert_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/particle.frag.spv" "kParticleFragSpv" "${GENERATED_SHADER_DIR}/particle_frag_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/skybox.vert.spv" "kSkyboxVertSpv" "${GENERATED_SHADER_DIR}/skybox_vert_spv.h")
embed_spv_shader(retro_renderer_vk "${GENERATED_SHADER_DIR}/skybox.frag.spv" "kSkyboxFragSpv" "${GENERATED_SHADER_DIR}/skybox_frag_spv.h")

add_dependencies(retro_renderer_vk retro_vk_shaders)
target_compile_definitions(retro_renderer_vk PRIVATE RETRO_EXPORT_DLL)
target_include_directories(retro_renderer_vk PRIVATE ${STB_INCLUDE_DIR} "${GENERATED_SHADER_DIR}")
target_link_libraries(retro_renderer_vk PRIVATE retro_sdk_public imgui)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_renderer_vk PRIVATE
        ${VULKAN_INCLUDE_DIR}
        ${SDL2_INCLUDE_DIR}
        ${ASSIMP_INCLUDE_DIR}
        ${GLM_INCLUDE_DIR}
        ${NLOHMANN_JSON_INCLUDE_DIR}
    )
    target_link_libraries(retro_renderer_vk PRIVATE
        ${VULKAN_LIBRARY}
        ${SDL2_LIBRARY}
        ${ASSIMP_LIBRARY}
    )
else()
    target_link_libraries(retro_renderer_vk PRIVATE
        Vulkan::Vulkan
        SDL2::SDL2
        assimp::assimp
        glm::glm
        nlohmann_json::nlohmann_json
    )
endif()
set_target_properties(retro_renderer_vk PROPERTIES OUTPUT_NAME "librenderer_vk" PREFIX "")
set_retro_output_dirs(retro_renderer_vk "${RETRO_BIN_DIR}")

# 3.2c DirectX 11 Renderer DLL (librenderer_dx11)
if(BUILD_DIRECTX)
    if(NOT WIN32)
        message(FATAL_ERROR "BUILD_DIRECTX is only supported on Windows.")
    endif()
    add_library(retro_renderer_dx11 SHARED
        renderer_dx11/Dx11Renderer.cpp
        renderer_dx11/Dx11TextureCache.cpp
        renderer_dx11/Dx11ModelLoader.cpp
        renderer_dx11/Dx11ParticleSystem.cpp
    )
    add_dependencies(retro_renderer_dx11 dx11_shaders_gen)
    target_compile_definitions(retro_renderer_dx11 PRIVATE RETRO_EXPORT_DLL)
    target_link_libraries(retro_renderer_dx11 PRIVATE retro_sdk_public imgui)
    target_include_directories(retro_renderer_dx11 PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}
        ${STB_INCLUDE_DIR}
    )
    if(MSVC AND NOT USE_VCPKG)
        target_include_directories(retro_renderer_dx11 PRIVATE ${SDL2_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${ASSIMP_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
        target_link_libraries(retro_renderer_dx11 PRIVATE retro_sdk_public ${SDL2_LIBRARY} ${ASSIMP_LIBRARY} d3d11 dxgi d3dcompiler)
    else()
        target_link_libraries(retro_renderer_dx11 PRIVATE retro_sdk_public SDL2::SDL2 assimp::assimp glm::glm nlohmann_json::nlohmann_json d3d11 dxgi d3dcompiler)
    endif()
    set_target_properties(retro_renderer_dx11 PROPERTIES OUTPUT_NAME "librenderer_dx11" PREFIX "")
    set_retro_output_dirs(retro_renderer_dx11 "${RETRO_BIN_DIR}")
endif()

# 3.2d Metal Renderer DLL (librenderer_metal)
if(BUILD_METAL)
    if(NOT APPLE)
        message(FATAL_ERROR "BUILD_METAL is only supported on Apple platforms.")
    endif()
    enable_language(OBJCXX)
    add_library(retro_renderer_metal SHARED
        renderer_metal/MetalRenderer.mm
    )
    target_compile_definitions(retro_renderer_metal PRIVATE RETRO_EXPORT_DLL)
    target_compile_options(retro_renderer_metal PRIVATE -fobjc-arc)
    target_link_libraries(retro_renderer_metal PRIVATE
        retro_sdk_public
        SDL2::SDL2
        "-framework Metal"
        "-framework QuartzCore"
        "-framework Foundation"
    )
    set_target_properties(retro_renderer_metal PROPERTIES OUTPUT_NAME "librenderer_metal" PREFIX "")
    set_retro_output_dirs(retro_renderer_metal "${RETRO_BIN_DIR}")
endif()

# 3. libphysics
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
set_target_properties(retro_physics PROPERTIES OUTPUT_NAME "libphysics" PREFIX "")
set_retro_output_dirs(retro_physics "${RETRO_BIN_DIR}")

# 4. libengine
add_library(retro_engine SHARED
    engine/Audio.cpp
    engine/FileSystem.cpp
    engine/Console.cpp
    engine/MapLoader.cpp
)
target_compile_definitions(retro_engine PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_engine PRIVATE retro_sdk_public)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_engine PRIVATE ${OPENAL_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro_engine PRIVATE ${OPENAL_LIBRARY})
else()
    target_link_libraries(retro_engine PRIVATE OpenAL::OpenAL nlohmann_json::nlohmann_json glm::glm)
endif()
set_target_properties(retro_engine PROPERTIES OUTPUT_NAME "libengine" PREFIX "")
set_retro_output_dirs(retro_engine "${RETRO_BIN_DIR}")

# 5. libbase
add_library(retro_base STATIC
    games/shared/World.cpp
    games/shared/Entity.cpp
    games/shared/WeaponSystem.cpp
    games/shared/AStar.cpp
    games/shared/BasePickup.cpp
    games/shared/prop_static.cpp
    games/shared/light.cpp
)
target_compile_definitions(retro_base PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_base PRIVATE retro_sdk_public retro_sdk_game)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_base PRIVATE ${GLM_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR})
else()
    target_link_libraries(retro_base PRIVATE glm::glm nlohmann_json::nlohmann_json)
endif()
set_target_properties(retro_base PROPERTIES OUTPUT_NAME "libbase" PREFIX "")

# 6. launcher
add_executable(retro_launcher launcher/main.cpp)
target_include_directories(retro_launcher PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(retro_launcher PRIVATE retro_sdk_public)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_launcher PRIVATE ${GLM_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR})
else()
    target_link_libraries(retro_launcher PRIVATE glm::glm)
endif()
set_target_properties(retro_launcher PROPERTIES OUTPUT_NAME "retro" PREFIX "")
set_retro_output_dirs(retro_launcher "${CMAKE_CURRENT_BINARY_DIR}")
if(WIN32 OR MSYS)
    target_link_libraries(retro_launcher PRIVATE ws2_32)
endif()
if(STEAM_BUILD)
    target_sources(retro_launcher PRIVATE steam/steam_bridge.cpp)
    target_compile_definitions(retro_launcher PRIVATE STEAM_BUILD)
    target_include_directories(retro_launcher PRIVATE steam)

    # Copy Steamworks redistributable library into bin/
    set(STEAMWORKS_SDK_DIR "${CMAKE_SOURCE_DIR}/../sdk" CACHE PATH "Path to Steamworks SDK")
    if(EXISTS "${STEAMWORKS_SDK_DIR}/redistributable_bin")
        if(WIN32)
            set(STEAM_BIN "${STEAMWORKS_SDK_DIR}/redistributable_bin/win64/steam_api64.dll")
        elseif(APPLE)
            set(STEAM_BIN "${STEAMWORKS_SDK_DIR}/redistributable_bin/osx/libsteam_api.dylib")
        elseif(UNIX)
            set(STEAM_BIN "${STEAMWORKS_SDK_DIR}/redistributable_bin/linux64/libsteam_api.so")
        endif()

        if(EXISTS "${STEAM_BIN}")
            add_custom_command(TARGET retro_launcher POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${STEAM_BIN}"
                    "${RETRO_BIN_DIR}"
                COMMENT "Copying Steamworks redistributable library to ${RETRO_BIN_DIR}"
            )
        endif()
    endif()
endif()

# 7. libcompiler (loaded dynamically by launcher -compiler)
add_library(retro_compiler SHARED
    compiler/main.cpp 
    compiler/JsonParser.cpp 
    compiler/BrushBuilder.cpp
    compiler/LumpPacker.cpp 
    compiler/LightBaker.cpp 
    compiler/NavGridBuilder.cpp
    compiler/NodeGraphBuilder.cpp
)
target_compile_definitions(retro_compiler PRIVATE RETRO_EXPORT_DLL)
target_include_directories(retro_compiler PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(retro_compiler PRIVATE retro_sdk_public retro_sdk_game)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_compiler PRIVATE ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
else()
    target_link_libraries(retro_compiler PRIVATE nlohmann_json::nlohmann_json glm::glm)
endif()
set_target_properties(retro_compiler PROPERTIES OUTPUT_NAME "libcompiler" PREFIX "")
set_retro_output_dirs(retro_compiler "${RETRO_BIN_DIR}")

# 8. libeditor (loaded dynamically by launcher -editor)
add_library(retro_editor SHARED
    editor/Main.cpp editor/Globals.cpp editor/Brush.cpp
    editor/Entity.cpp editor/UndoStack.cpp editor/Layout.cpp
    editor/Property.cpp editor/Material.cpp editor/Log.cpp
    editor/View2D.cpp editor/MapIO.cpp editor/Menu.cpp
    editor/GL.cpp editor/Picking.cpp editor/Gizmo.cpp
    editor/Viewport.cpp editor/Input.cpp editor/BVH.cpp
    editor/Common.cpp editor/Scene.cpp editor/Graph.cpp
    editor/TextureCache.cpp
)
add_dependencies(retro_editor editor_shaders_gen)
target_compile_definitions(retro_editor PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_editor PRIVATE retro_sdk_public retro_sdk_game)
target_include_directories(retro_editor PRIVATE ${STB_INCLUDE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_editor PRIVATE ${SDL2_INCLUDE_DIR} ${GLEW_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR} ${GLM_INCLUDE_DIR})
    target_link_libraries(retro_editor PRIVATE imgui imguizmo imgui_node_editor ${SDL2_LIBRARY} ${GLEW_LIBRARY} OpenGL::GL)
else()
    target_link_libraries(retro_editor PRIVATE imgui imguizmo imgui_node_editor SDL2::SDL2 glm::glm GLEW::GLEW OpenGL::GL nlohmann_json::nlohmann_json)
endif()
set_target_properties(retro_editor PROPERTIES OUTPUT_NAME "libeditor" PREFIX "")
set_retro_output_dirs(retro_editor "${RETRO_BIN_DIR}")


# 9a. libserver (for hl2)
add_library(hl2server SHARED
    games/hl2/ServerGame.cpp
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
    games/hl2/logic_auto.cpp
    games/hl2/logic_relay.cpp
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
    games/hl2/filter_activator_name.cpp
    games/hl2/filter_activator_class.cpp
    games/hl2/env_fire.cpp
    games/hl2/env_spark.cpp
    games/hl2/env_steam.cpp
    games/hl2/scripted_sequence.cpp
    games/hl2/ambient_generic.cpp
    games/hl2/func_brush.cpp
    games/hl2/logic_timer.cpp
    games/hl2/env_firesource.cpp
    games/hl2/logic_choreographed_scene.cpp
    games/hl2/env_microphone.cpp
)
target_compile_definitions(hl2server PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(hl2server PRIVATE retro_sdk_public retro_sdk_game retro_base)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(hl2server PRIVATE ${GLM_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR})
else()
    target_link_libraries(hl2server PRIVATE glm::glm)
endif()
set_target_properties(hl2server PROPERTIES OUTPUT_NAME "libserver" PREFIX "")
set_retro_output_dirs(hl2server "${HL2_BIN_DIR}")

# 9b. libclient (for hl2)
add_library(hl2client SHARED
    games/hl2/ClientGame.cpp
)
target_compile_definitions(hl2client PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(hl2client PRIVATE retro_sdk_public retro_sdk_game)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(hl2client PRIVATE ${GLM_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR})
else()
    target_link_libraries(hl2client PRIVATE glm::glm)
endif()
set_target_properties(hl2client PROPERTIES OUTPUT_NAME "libclient" PREFIX "")
set_retro_output_dirs(hl2client "${HL2_BIN_DIR}")

# 10.  dedicated_server -> libdedicated (loaded dynamically by launcher -dedicated)
add_library(retro_dedicated SHARED
    dedicated_server/main.cpp
)
target_compile_definitions(retro_dedicated PRIVATE RETRO_EXPORT_DLL)
target_link_libraries(retro_dedicated PRIVATE retro_sdk_public)
if(MSVC AND NOT USE_VCPKG)
    target_include_directories(retro_dedicated PRIVATE ${GLM_INCLUDE_DIR} ${NLOHMANN_JSON_INCLUDE_DIR})
else()
    target_link_libraries(retro_dedicated PRIVATE glm::glm)
endif()
if(WIN32 OR MSYS)
    target_link_libraries(retro_dedicated PRIVATE ws2_32)
endif()
set_target_properties(retro_dedicated PROPERTIES OUTPUT_NAME "libdedicated" PREFIX "")
set_retro_output_dirs(retro_dedicated "${RETRO_BIN_DIR}")
