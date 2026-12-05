#pragma once
#include "Common.h"
#include "GameTypes.h"
#include "MapLoader.h"
#include "ModelLoader.h"

struct AnimatedModel {
    std::vector<Mesh> meshes;
    std::unordered_map<std::string, BoneInfo> boneMap;
    int boneCounter = 0;
    std::vector<Animation> anims;
    const aiScene* scene = nullptr;
};

struct RenderAssets {
    GLuint mapProgram = 0;
    GLuint entityProgram = 0;
    GLuint gunProgram = 0;
    
    GLuint mapVAO = 0, mapVBO = 0, mapEBO = 0;
    GLuint boxVAO = 0, boxVBO = 0, boxEBO = 0;
    GLuint gunVAO = 0, gunVBO = 0, gunEBO = 0;
    GLuint gunIndexCount = 0;
    GLuint boxIndexCount = 0;
    std::vector<GLuint> materialTexIds;
    GLuint whiteTex = 0;

    GLuint skyboxProgram = 0;
    GLuint skyboxVAO = 0, skyboxVBO = 0;
    GLuint skyboxTex = 0;    

    GLuint modelProgram = 0;
    GLuint weaponProgram = 0;

    std::unordered_map<std::string, AnimatedModel> animatedModels; // 👈 统一管理

    // 👈 新增：静态模型缓存表
    std::unordered_map<std::string, std::vector<Mesh>> staticModels;
    std::unordered_map<std::string, GLuint> propTextures; // 如果贴图是按模型拆分的

    GLuint staticProgram = 0;   
};

void InitRender(RenderAssets& render, const MapData& mapData);
void ShutdownRender(RenderAssets& render);

void RenderFrame(RenderAssets& render, const PlayerState& player, const GameRenderSnapshot& snapshot,
                 const MapData& mapData, const std::vector<BulletHole>& bulletHoles, int scrW, int scrH);
