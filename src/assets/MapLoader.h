// src/assets/MapLoader.h
#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <map> // for gcc13 + nlohmann_json
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include "MapFormat.h"
#include "AssetExport.h"
#include "MeshView.h"

struct ASSET_API MapData {
    // ---- 渲染网格：stride 11 (pos3 + normal3 + color3 + uv2) ----
    // 消费者：Render::InitRender / Render::RenderFrame
    // ⚠️ 不要传给 Physics::CreateStaticMesh
    uint32_t nv = 0, ni = 0;
    std::vector<float> verts;
    std::vector<uint32_t> indices;

    // ---- 碰撞网格：stride 3 (pos3 only) ----
    // 消费者：Physics::CreateStaticMesh（通过 GetCollisionMeshView()）
    uint32_t cnv = 0, cni = 0;
    std::vector<float> collisionVerts;
    std::vector<uint32_t> collisionIndices;

    // 碰撞网格视图 —— 供 Physics::CreateStaticMesh 使用
    CollisionMeshView GetCollisionMeshView() const {
        return { collisionVerts.data(), collisionIndices.data(), cnv, cni };
    }

    // 出生点
    float spawnPos[3] = { 0, 128, -400 };
    float spawnAngles[3] = { 0, 0, 0 };

    // Triggers
    std::vector<glm::vec3> triggerMins, triggerMaxs;
    std::vector<std::string> triggerTargets;

    // Physbox
    std::vector<glm::vec3> physboxMins, physboxMaxs;

    // Doors
    struct DoorInfo {
        glm::vec3 mins, maxs;
        glm::vec3 openDir;
        float openDist = 128.0f;
        float speed = 100.0f;
        float waitTime = 4.0f;
        float openAmount = 0.0f;
        bool isOpening = false;
        float waitTimer = 0.0f;
        std::string targetname;
    };
    std::vector<DoorInfo> doors;

    // 敌人与桶
    std::vector<glm::vec3> zombieSpawns;
    std::vector<glm::vec3> barrelSpawns;

    // v3: 实体 KV 透传
    struct EntityKV {
        std::string classname;
        glm::vec3   origin{0};
        glm::vec3   angles{0};
        glm::vec3   bboxMins{-32};
        glm::vec3   bboxMaxs{ 32};
        nlohmann::json kv = nlohmann::json::object(); // properties + __connections + __customs
        std::string modelName;
    };
    std::vector<EntityKV> entities;

    // NavGrid
    float navMinX = 0, navMinZ = 0, navCellSize = 32.0f;
    uint32_t navCols = 0, navRows = 0;
    std::vector<uint8_t> navWalkable;    
    std::vector<float> navHeights; // 👈 加这个

    // 👈 新增：导航节点图
    struct NodeData {
        glm::vec3 pos;
        std::vector<uint32_t> links;
    };
    std::vector<NodeData> navNodes;    

    // v6: 材质分组
    struct MaterialGroup {
        std::string name;
        uint32_t    indexOffset = 0;
        uint32_t    indexCount  = 0;
    };
    std::vector<MaterialGroup> materialGroups;    

    std::string skyName = "sky_wasteland02"; // 👈 新增
};

ASSET_API bool LoadMap(const char* filename, MapData& outData);