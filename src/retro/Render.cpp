#include "Render.h"
#include "BVH.h"
#include "FileSystem.h"
#include "TextureCache.h"     // 👈 新增
#include "AnimationHelper.h"
#include "ParticleSystem.h"

#ifdef _MSC_VER
#include "SDL.h"
#else
#include <SDL2/SDL.h>
#endif

#include <cstdio>
#include <vector>
#include <string>

#include "shaders_generated.h"

void InitRender(RenderAssets& render, const MapData& mapData) {
    glGenVertexArrays(1, &render.mapVAO); glGenBuffers(1, &render.mapVBO); glGenBuffers(1, &render.mapEBO);
    glBindVertexArray(render.mapVAO);
    glBindBuffer(GL_ARRAY_BUFFER, render.mapVBO); glBufferData(GL_ARRAY_BUFFER, mapData.verts.size() * 4, mapData.verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, render.mapEBO); glBufferData(GL_ELEMENT_ARRAY_BUFFER, mapData.indices.size() * 4, mapData.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(9 * sizeof(float)));

    // ================= 编译三个 Program =================
    auto compile_shader = [](GLenum type, const char* src) {
        GLuint s = glCreateShader(type); 
        glShaderSource(s, 1, &src, nullptr); 
        glCompileShader(s); 
        // 可以加个错误检查
        GLint success;
        glGetShaderiv(s, GL_COMPILE_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetShaderInfoLog(s, 512, nullptr, infoLog);
            printf("[Shader] Compile error: %s\n", infoLog);
        }
        return s;
    };
    auto link_program = [&](const char* vs_src, const char* fs_src) {
        GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
        GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
        GLuint prog = glCreateProgram();
        glAttachShader(prog, vs); glAttachShader(prog, fs); glLinkProgram(prog);
        glDeleteShader(vs); glDeleteShader(fs);
        return prog;
    };

    render.mapProgram    = link_program(Shaders::game_common_vert, Shaders::game_map_frag);
    render.entityProgram = link_program(Shaders::game_common_vert, Shaders::game_entity_frag);
    render.gunProgram    = link_program(Shaders::game_common_vert, Shaders::game_gun_frag);
    render.skyboxProgram = link_program(Shaders::skybox_vert, Shaders::skybox_frag);
    render.modelProgram = link_program(Shaders::entity_skinned_vert, Shaders::entity_model_frag);
    render.weaponProgram = link_program(Shaders::entity_skinned_vert, Shaders::game_weapon_skinned_frag); 

        // 编译静态模型 Shader
    render.staticProgram = link_program(Shaders::game_common_vert, Shaders::static_model_frag);

    // Box Geometry
    std::vector<float> box_verts = {
        -1,-1,-1, 0,0,-1,   1,-1,-1, 0,0,-1,   1, 1,-1, 0,0,-1,  -1, 1,-1, 0,0,-1,
        -1,-1, 1, 0,0, 1,   1,-1, 1, 0,0, 1,   1, 1, 1, 0,0, 1,  -1, 1, 1, 0,0, 1,
        -1,-1,-1, -1,0,0,  -1,-1, 1, -1,0,0,  -1, 1, 1, -1,0,0,  -1, 1,-1, -1,0,0,
         1,-1,-1,  1,0,0,   1,-1, 1,  1,0,0,   1, 1, 1,  1,0,0,   1, 1,-1,  1,0,0,
        -1, 1,-1, 0,1,0,   1, 1,-1, 0,1,0,   1, 1, 1, 0,1,0,  -1, 1, 1, 0,1,0,
        -1,-1,-1, 0,-1,0,  -1,-1, 1, 0,-1,0,  1,-1, 1, 0,-1,0,  1,-1,-1, 0,-1,0,
    };
    std::vector<uint32_t> box_idx = {
        0,1,2, 0,2,3,  4,5,6, 4,6,7,  8,9,10, 8,10,11,  12,13,14, 12,14,15,  16,17,18, 16,18,19,  20,21,22, 20,22,23,
    };
    render.boxIndexCount = (GLuint)box_idx.size();
    glGenVertexArrays(1, &render.boxVAO); glGenBuffers(1, &render.boxVBO); glGenBuffers(1, &render.boxEBO);
    glBindVertexArray(render.boxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, render.boxVBO); glBufferData(GL_ARRAY_BUFFER, box_verts.size() * 4, box_verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, render.boxEBO); glBufferData(GL_ELEMENT_ARRAY_BUFFER, box_idx.size() * 4, box_idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));

    // Gun Geometry
    std::vector<float> gun_verts; std::vector<uint32_t> gun_idx;
    int segments = 16; float radius = 0.1f; float length = 1.0f;
    for (int i = 0; i <= segments; i++) {
        float angle = (float)i / segments * 2.0f * 3.14159265f;
        float x = cosf(angle) * radius; float y = sinf(angle) * radius;
        float nx = cosf(angle); float ny = sinf(angle);
        gun_verts.insert(gun_verts.end(), {x, y, -length, nx, ny, 0.0f, x, y, 0.0f, nx, ny, 0.0f});
    }
    for (int i = 0; i < segments; i++) {
        int base = i * 2;
        gun_idx.insert(gun_idx.end(), {(uint32_t)base, (uint32_t)base+1, (uint32_t)base+2, (uint32_t)base+1, (uint32_t)base+3, (uint32_t)base+2});
    }
    render.gunIndexCount = (GLuint)gun_idx.size();
    glGenVertexArrays(1, &render.gunVAO); glGenBuffers(1, &render.gunVBO); glGenBuffers(1, &render.gunEBO);
    glBindVertexArray(render.gunVAO);
    glBindBuffer(GL_ARRAY_BUFFER, render.gunVBO); glBufferData(GL_ARRAY_BUFFER, gun_verts.size() * 4, gun_verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, render.gunEBO); glBufferData(GL_ELEMENT_ARRAY_BUFFER, gun_idx.size() * 4, gun_idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    
    // White Texture (兜底，防止非地图物体绑定空纹理变黑)
    uint8_t whitePixel[4] = {255,255,255,255};
    glGenTextures(1, &render.whiteTex);
    glBindTexture(GL_TEXTURE_2D, render.whiteTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // 加载贴图（统一走 TextureCache，去重 + 缓存 + fallback 都在里面）
    TextureCache::Init();
    render.materialTexIds.resize(mapData.materialGroups.size(), 0);
    for (size_t i = 0; i < mapData.materialGroups.size(); ++i) {
        render.materialTexIds[i] =
            TextureCache::GetTexture(mapData.materialGroups[i].name);
    }
    glBindVertexArray(0);  

    // 生成立方体顶点数据 (36 个顶点)
    float skyboxVertices[] = {
        -1.0f,  1.0f, -1.0f,  -1.0f, -1.0f, -1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,   1.0f,  1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f,  -1.0f, -1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f,  1.0f, -1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,
         1.0f, -1.0f, -1.0f,   1.0f, -1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f,  1.0f, -1.0f,   1.0f, -1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f, -1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,
        -1.0f,  1.0f, -1.0f,   1.0f,  1.0f, -1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f,  1.0f
    };
    glGenVertexArrays(1, &render.skyboxVAO);
    glGenBuffers(1, &render.skyboxVBO);
    glBindVertexArray(render.skyboxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, render.skyboxVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), &skyboxVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

    std::string prefix = "skybox/" + mapData.skyName;
    std::vector<std::string> faces = {
        prefix + "rt", prefix + "lf",
        prefix + "up", prefix + "dn",
        prefix + "bk", prefix + "ft"
    };
    render.skyboxTex = TextureCache::GetCubemap(faces);

    ParticleSystem::Instance().Init();
}

void ShutdownRender(RenderAssets& render) {
    // 1. 清理 Shader Program
    glDeleteProgram(render.mapProgram);
    glDeleteProgram(render.entityProgram);
    glDeleteProgram(render.gunProgram);
    glDeleteProgram(render.skyboxProgram);
    
    // 👈 新增：清理漏掉的 Shader
    glDeleteProgram(render.modelProgram);
    glDeleteProgram(render.weaponProgram);
    glDeleteProgram(render.staticProgram);

    // 2. 清理基础 VAO/VBO/EBO
    glDeleteVertexArrays(1, &render.mapVAO); glDeleteBuffers(1, &render.mapVBO); glDeleteBuffers(1, &render.mapEBO);
    glDeleteVertexArrays(1, &render.boxVAO); glDeleteBuffers(1, &render.boxVBO); glDeleteBuffers(1, &render.boxEBO);
    glDeleteVertexArrays(1, &render.gunVAO); glDeleteBuffers(1, &render.gunVBO); glDeleteBuffers(1, &render.gunEBO);
    glDeleteVertexArrays(1, &render.skyboxVAO); glDeleteBuffers(1, &render.skyboxVBO);
    
    // 3. 清理贴图
    if (render.whiteTex) glDeleteTextures(1, &render.whiteTex);
    if (render.skyboxTex) glDeleteTextures(1, &render.skyboxTex);  

    // 👈 新增：清理静态模型和动态模型缓存中的 VAO/VBO/EBO
    for (auto& [name, meshes] : render.staticModels) {
        for (auto& mesh : meshes) {
            glDeleteVertexArrays(1, &mesh.VAO);
            glDeleteBuffers(1, &mesh.VBO);
            glDeleteBuffers(1, &mesh.EBO);
        }
    }
    render.staticModels.clear();

    for (auto& [name, animModel] : render.animatedModels) {
        for (auto& mesh : animModel.meshes) {
            glDeleteVertexArrays(1, &mesh.VAO);
            glDeleteBuffers(1, &mesh.VBO);
            glDeleteBuffers(1, &mesh.EBO);
        }
    }
    render.animatedModels.clear();

    // 4. 其他清理
    TextureCache::Shutdown();
    render.materialTexIds.clear();
    
    printf("[Render] Shutdown complete.\n");
}

void RenderFrame(RenderAssets& render, const PlayerState& player, const GameRenderSnapshot& snapshot,
                 const MapData& mapData, int scrW, int scrH) {
    
    glm::mat4 projection = glm::perspective(glm::radians(85.0f), (float)scrW / (float)scrH, 0.1f, 100000.0f);
    glm::vec3 eyePos = player.GetEyePos();
    glm::mat4 view = glm::lookAt(eyePos, eyePos + player.GetForward(), glm::vec3(0, 1, 0));
    glm::mat4 model = glm::mat4(1.0f);

    glViewport(0, 0, scrW, scrH);
    glClearColor(0.12f, 0.14f, 0.18f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);


    // 渲染天空盒
    glDepthFunc(GL_LEQUAL);
    glUseProgram(render.skyboxProgram);
    glDepthMask(GL_FALSE); 
    
    glm::mat4 viewNoTranslation = glm::mat4(glm::mat3(view));
    glUniformMatrix4fv(glGetUniformLocation(render.skyboxProgram, "uProjection"), 1, GL_FALSE, glm::value_ptr(projection));
    glUniformMatrix4fv(glGetUniformLocation(render.skyboxProgram, "uView"), 1, GL_FALSE, glm::value_ptr(viewNoTranslation));
    
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, render.skyboxTex);
    glUniform1i(glGetUniformLocation(render.skyboxProgram, "uSkybox"), 0);
    
    glBindVertexArray(render.skyboxVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);

    // ================== 1. 渲染地图 ==================
    glUseProgram(render.mapProgram);
    glDisable(GL_CULL_FACE);
    
    glm::mat4 mvp = projection * view * model;
    glUniformMatrix4fv(glGetUniformLocation(render.mapProgram, "uMVP"), 1, GL_FALSE, glm::value_ptr(mvp));
    glUniformMatrix4fv(glGetUniformLocation(render.mapProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(model));
    glUniform1i(glGetUniformLocation(render.mapProgram, "uTex"), 0);
    
    GLint alphaTestLoc = glGetUniformLocation(render.mapProgram, "uAlphaTest");

    glBindVertexArray(render.mapVAO);
    for (size_t i = 0; i != mapData.materialGroups.size(); ++i) {
        if (mapData.materialGroups[i].name.find("toolsskybox") != std::string::npos) continue;
        const auto& g = mapData.materialGroups[i];
        if (g.indexCount == 0) continue;

        std::string matName = g.name;
        std::transform(matName.begin(), matName.end(), matName.begin(), ::tolower);
        
        bool isAlpha = false;
        if (matName.find("glass") != std::string::npos ||
            matName.find("grate") != std::string::npos ||
            matName.find("fence") != std::string::npos ||
            matName.find("wire") != std::string::npos ||
            matName.find("tree") != std::string::npos ||
            matName.find("window") != std::string::npos) {
            isAlpha = true;
        }

        glUniform1i(alphaTestLoc, isAlpha ? 1 : 0);

        glActiveTexture(GL_TEXTURE0);
        GLuint tex = render.materialTexIds[i] ? render.materialTexIds[i] : render.whiteTex;
        glBindTexture(GL_TEXTURE_2D, tex);
        glDrawElements(GL_TRIANGLES, g.indexCount, GL_UNSIGNED_INT, (void*)(g.indexOffset * sizeof(uint32_t)));
    }

    // ================== 2. 渲染实体 (POD Snapshot) ==================
    glUseProgram(render.entityProgram);
    glDisable(GL_CULL_FACE);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, render.whiteTex);

    GLint entColorLoc = glGetUniformLocation(render.entityProgram, "uColor");
    GLint entMvpLoc   = glGetUniformLocation(render.entityProgram, "uMVP");
    GLint entModelLoc = glGetUniformLocation(render.entityProgram, "uModel");

    for (int i = 0; i != snapshot.boxCount; ++i) {
        const GameRenderBox& box = snapshot.boxes[i];
        
        // 丧尸单独处理，跳过
        if (box.entityType == 3) continue; 

        std::string modelName = box.modelName;
        
        // 如果模型名为空，跳过
        if (modelName.empty()) continue;
            
        // 懒加载：如果缓存里没有，就去读文件
        if (render.staticModels.find(modelName) == render.staticModels.end()) {
            std::vector<Mesh> newMeshes = ModelLoader::LoadStaticModel(modelName);
            render.staticModels[modelName] = newMeshes;
        }

        // 获取模型，如果为空，说明加载失败，直接跳过不画白方块！
        const auto& meshes = render.staticModels[modelName];
        if (meshes.empty()) continue; 

        // --- 画模型 ---
        glUseProgram(render.modelProgram); 
        glDisable(GL_CULL_FACE);
        
        glm::mat4 box_model = glm::translate(glm::mat4(1.0f), box.center)
                            * glm::rotate(glm::mat4(1.0f), glm::radians(box.yaw), glm::vec3(0.0f, 1.0f, 0.0f))
                            * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f)); 

        glm::mat4 mvp = projection * view * box_model;
        
        glUniformMatrix4fv(glGetUniformLocation(render.modelProgram, "uMVP"), 1, GL_FALSE, glm::value_ptr(mvp));
        glUniformMatrix4fv(glGetUniformLocation(render.modelProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(box_model));
        
        // 传光照参数...
        glm::vec3 sunDir   = glm::normalize(glm::vec3(-0.3f, -1.0f, -0.5f));
        glm::vec3 sunColor = glm::vec3(0.55f, 0.65f, 0.85f);
        glm::vec3 ambient  = glm::vec3(0.18f, 0.20f, 0.25f);
        glUniform3fv(glGetUniformLocation(render.modelProgram, "uSunDir"),   1, &sunDir[0]);
        glUniform3fv(glGetUniformLocation(render.modelProgram, "uSunColor"), 1, &sunColor[0]);
        glUniform3fv(glGetUniformLocation(render.modelProgram, "uAmbient"),  1, &ambient[0]);
        glUniform3fv(glGetUniformLocation(render.modelProgram, "uCameraPos"),1, &eyePos[0]);

        std::vector<glm::mat4> boneMatrices(100, glm::mat4(1.0f));
        glUniformMatrix4fv(glGetUniformLocation(render.modelProgram, "uBones"), 100, GL_FALSE, glm::value_ptr(boneMatrices[0]));

        for (const auto& mesh : meshes) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mesh.textureID ? mesh.textureID : render.whiteTex);
            glUniform1i(glGetUniformLocation(render.modelProgram, "uTex"), 0);

            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, mesh.normalMapID ? mesh.normalMapID : render.whiteTex);
            glUniform1i(glGetUniformLocation(render.modelProgram, "uNormalMap"), 1);

            glBindVertexArray(mesh.VAO);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, 0);
        }
        
        glUseProgram(render.entityProgram);
        glBindVertexArray(render.boxVAO);
    }

    // 重力光束
    if (snapshot.holdingObject) {
        glm::vec3 boxPos = snapshot.heldCenter;
        glm::vec3 mid = (eyePos + boxPos) * 0.5f;
        float len = glm::length(boxPos - eyePos);
        if (len > 0.1f) {
            glm::vec3 dir = glm::normalize(boxPos - eyePos);
            glm::vec3 up(0, 1, 0);
            if (fabsf(glm::dot(up, dir)) > 0.99f) up = glm::vec3(1, 0, 0);
            glm::vec3 right = glm::normalize(glm::cross(up, dir));
            up = glm::cross(dir, right);
            glm::mat4 beam = glm::translate(glm::mat4(1.0f), mid);
            beam[0] = glm::vec4(right, 0); beam[1] = glm::vec4(up, 0); beam[2] = glm::vec4(dir, 0);
            beam = beam * glm::scale(glm::mat4(1.0f), glm::vec3(0.6f, 0.6f, len * 0.5f));
            glUniform3f(entColorLoc, 0.3f, 0.8f, 1.0f);
            glUniformMatrix4fv(entMvpLoc, 1, GL_FALSE, glm::value_ptr(projection * view * beam));
            glUniformMatrix4fv(entModelLoc, 1, GL_FALSE, glm::value_ptr(beam));
            glDrawElements(GL_TRIANGLES, render.boxIndexCount, GL_UNSIGNED_INT, 0);
        }
    }

    // ================== 渲染敌人（丧尸骨骼模型） ==================
    glUseProgram(render.modelProgram); 
    glDisable(GL_CULL_FACE);

    glm::vec3 sunDir   = glm::normalize(glm::vec3(-0.3f, -1.0f, -0.5f));
    glm::vec3 sunColor = glm::vec3(0.55f, 0.65f, 0.85f);
    glm::vec3 ambient  = glm::vec3(0.18f, 0.20f, 0.25f);

    glUniform3fv(glGetUniformLocation(render.modelProgram, "uSunDir"),   1, &sunDir[0]);
    glUniform3fv(glGetUniformLocation(render.modelProgram, "uSunColor"), 1, &sunColor[0]);
    glUniform3fv(glGetUniformLocation(render.modelProgram, "uAmbient"),  1, &ambient[0]);
    glUniform3fv(glGetUniformLocation(render.modelProgram, "uCameraPos"),1, &eyePos[0]);

    float globalTime = (float)SDL_GetTicks() / 1000.0f;

    for (int i = 0; i != snapshot.boxCount; ++i) {
        const GameRenderBox& box = snapshot.boxes[i];
        if (box.entityType != 3) continue; 
        
        std::string modelName = box.modelName;
        if (modelName.empty()) continue; 

        // 懒加载（如果没预加载到）
        if (render.animatedModels.find(modelName) == render.animatedModels.end()) {
            printf("[Render] Lazy loading zombie: %s\n", modelName.c_str());
            AnimatedModel animModel;
            LoadedModelData data = ModelLoader::LoadModel(modelName, animModel.boneMap, animModel.boneCounter, animModel.anims);
            animModel.meshes = data.meshes;
            animModel.scene = data.scene;
            render.animatedModels[modelName] = animModel;
        }

        const auto& model = render.animatedModels[modelName];
        // 👈 安全校验：模型或场景为空则跳过
        if (model.meshes.empty() || !model.scene) continue;

        glm::vec3 feetPos = box.center - glm::vec3(0.0f, box.halfExtents.y - 10.0f, 0.0f);
        glm::mat4 enemyModel = glm::mat4(1.0f);
        enemyModel = glm::translate(enemyModel, feetPos);
        enemyModel = glm::rotate(enemyModel, glm::radians(box.yaw), glm::vec3(0.0f, 1.0f, 0.0f));
        enemyModel = glm::scale(enemyModel, glm::vec3(1.0f)); 

        glm::mat4 enemyMvp = projection * view * enemyModel;
        glUniformMatrix4fv(glGetUniformLocation(render.modelProgram, "uMVP"),   1, GL_FALSE, glm::value_ptr(enemyMvp));
        glUniformMatrix4fv(glGetUniformLocation(render.modelProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(enemyModel));

        std::vector<glm::mat4> boneMatrices(100, glm::mat4(1.0f));
        
        int animIdx = -1;
        std::string targetAnim;
        switch (box.animState) {
            case 0: targetAnim = "Idle01"; break;
            case 1: targetAnim = "a_walk2"; break;
            case 2: targetAnim = "attackD"; break;
            case 3: targetAnim = "physflinch3"; break;
            case 4: targetAnim = "slump_a"; break;
            default: targetAnim = "Idle01"; break;
        }
        for (size_t a = 0; a < model.anims.size(); ++a) {
            if (model.anims[a].name.find(targetAnim) != std::string::npos) { 
                animIdx = (int)a; 
                break; 
            }
        }

        if (animIdx >= 0) {
            const auto& anim = model.anims[animIdx];
            float animTime = globalTime;
            if (anim.duration > 0.0f) animTime = fmod(animTime, anim.duration);

            // 👈 改用 model.scene，彻底断绝全局污染
            AnimHelper::BuildSkinningMatrices(
                model.scene->mRootNode,
                anim, animTime,
                model.boneMap, 
                boneMatrices
            );
        }

        glUniformMatrix4fv(glGetUniformLocation(render.modelProgram, "uBones"), 100, GL_FALSE, glm::value_ptr(boneMatrices[0]));

        for (const auto& mesh : model.meshes) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mesh.textureID ? mesh.textureID : render.whiteTex);
            glUniform1i(glGetUniformLocation(render.modelProgram, "uTex"), 0);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, mesh.normalMapID ? mesh.normalMapID : render.whiteTex);
            glUniform1i(glGetUniformLocation(render.modelProgram, "uNormalMap"), 1);
            glBindVertexArray(mesh.VAO);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, 0);
        }
    }

    // ================== 3. 渲染第一人称武器 ==================
    glUseProgram(render.weaponProgram); 
    glDisable(GL_CULL_FACE); 
    
    // 👈 从快照里直接拿武器数据
    std::string weaponPath = snapshot.weaponView.modelPath;
    
    if (render.animatedModels.find(weaponPath) == render.animatedModels.end()) {
        AnimatedModel wModel;
        LoadedModelData wData = ModelLoader::LoadModel(weaponPath, wModel.boneMap, wModel.boneCounter, wModel.anims);
        wModel.meshes = wData.meshes;
        wModel.scene = wData.scene;
        render.animatedModels[weaponPath] = wModel;
    }
    
    const auto& weapon = render.animatedModels[weaponPath];

    // 👈 安全校验
    if (!weapon.meshes.empty() && weapon.scene) {
        std::vector<glm::mat4> gunBones(100, glm::mat4(1.0f));
        
        if (!weapon.anims.empty()) {
            int animIdx = 0;
            for (size_t i = 0; i < weapon.anims.size(); ++i) {
                if (weapon.anims[i].name.find("idle") != std::string::npos) { animIdx = i; break; }
            }
            const auto& anim = weapon.anims[animIdx];
            float animTime = globalTime;
            if (anim.duration > 0.0f) animTime = fmod(animTime, anim.duration);
            
            // 👈 改用 weapon.scene
            AnimHelper::BuildSkinningMatrices(
                weapon.scene->mRootNode, 
                anim, animTime, 
                weapon.boneMap, 
                gunBones
            );
        }
        
        glUniformMatrix4fv(glGetUniformLocation(render.weaponProgram, "uBones"), 100, GL_FALSE, glm::value_ptr(gunBones[0]));

        glm::mat4 gunProj = glm::perspective(glm::radians(60.0f), (float)scrW / (float)scrH, 0.05f, 10.0f);
        
        float recoilOffset = 0.0f, recoilPitch = 0.0f;
        if (snapshot.recoilTimer > 0.0f && snapshot.recoilDuration > 0.0f) {
            float progress = snapshot.recoilTimer / snapshot.recoilDuration;
            recoilOffset = progress * -0.05f;
            recoilPitch = progress * 10.0f;
        }
/*
        float testScale = 0.02f; 
        
        // 注意这个 -0.6f 和后面的 ++ 偏移，可能要改成 -100.0f 这种巨大的负数
        // 如果你发现枪太小或太大，猛调 testScale
        glm::mat4 gunBase = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.1f)); 
        //gunBase = glm::rotate(gunBase, glm::radians(-180.0f), glm::vec3(1, 0, 0));
        gunBase = glm::rotate(gunBase, glm::radians(-180.0f), glm::vec3(0, 1, 0));
        //gunBase = glm::rotate(gunBase, glm::radians(-180.0f), glm::vec3(0, 0, 1));
        gunBase = glm::scale(gunBase, glm::vec3(testScale)); 
*/
        // 👈 完全根据数据生成矩阵！
        // 1. 平移 (Offset + Recoil)
        glm::vec3 finalPos = snapshot.weaponView.offset + glm::vec3(0.0f, 0.0f, recoilOffset);
        glm::mat4 gunBase = glm::translate(glm::mat4(1.0f), finalPos);

        // 2. 旋转 (先 X 后 Y 后 Z)
        gunBase = glm::rotate(gunBase, glm::radians(snapshot.weaponView.rotation.x), glm::vec3(1, 0, 0));
        gunBase = glm::rotate(gunBase, glm::radians(snapshot.weaponView.rotation.y), glm::vec3(0, 1, 0));
        gunBase = glm::rotate(gunBase, glm::radians(snapshot.weaponView.rotation.z), glm::vec3(0, 0, 1));

        // 3. 后坐力 (永远绕着 X 轴)
        gunBase = glm::rotate(gunBase, glm::radians(recoilPitch), glm::vec3(1, 0, 0)); 

        // 4. 缩放
        gunBase = glm::scale(gunBase, snapshot.weaponView.scale); 

        glm::mat4 gunMvp = gunProj * gunBase;

        glUniformMatrix4fv(glGetUniformLocation(render.weaponProgram, "uMVP"), 1, GL_FALSE, glm::value_ptr(gunMvp));
        glUniformMatrix4fv(glGetUniformLocation(render.weaponProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(gunBase));

        glm::vec3 fakeLight = glm::normalize(glm::vec3(0.0f, -1.0f, -1.0f));
        glUniform3fv(glGetUniformLocation(render.weaponProgram, "uFakeLightDir"), 1, glm::value_ptr(fakeLight));

        for (const auto& mesh : weapon.meshes) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mesh.textureID ? mesh.textureID : render.whiteTex);
            glUniform1i(glGetUniformLocation(render.weaponProgram, "uTex"), 0);
            glBindVertexArray(mesh.VAO);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, 0);
        }
    }

    ParticleSystem::Instance().Render(view, projection);

}