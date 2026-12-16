// sdk/public/MapData.h
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include "MapFormat.h"    // LumpDir / LumpString / 底层记录
#include "MeshView.h"     // CollisionMeshView（待确认）

struct MapData {
    // ---- 渲染网格：stride 11 (pos3 + normal3 + color3 + uv2) ----
    uint32_t nv = 0, ni = 0;
    std::vector<float>    verts;
    std::vector<uint32_t> indices;

    // ---- 碰撞网格：stride 3 (pos3 only) ----
    uint32_t cnv = 0, cni = 0;
    std::vector<float>    collisionVerts;
    std::vector<uint32_t> collisionIndices;

    CollisionMeshView GetCollisionMeshView() const {
        return { collisionVerts.data(), collisionIndices.data(), cnv, cni };
    }

    // ---- 实体 KV ----
    struct EntityKV {
        std::string    classname;
        glm::vec3      origin{0.0f};
        glm::vec3      angles{0.0f};
        glm::vec3      bboxMins{-32.0f};
        glm::vec3      bboxMaxs{ 32.0f};
        nlohmann::json kv = nlohmann::json::object();
    };
    std::vector<EntityKV> entities;

    // ---- NavGrid ----
    float    navMinX = 0.0f, navMinZ = 0.0f, navCellSize = 32.0f;
    uint32_t navCols = 0, navRows = 0;
    std::vector<uint8_t> navWalkable;
    std::vector<float>   navHeights;

    // ---- 导航节点图 ----
    struct NodeData {
        glm::vec3             pos{0.0f};
        std::vector<uint32_t> links;
    };
    std::vector<NodeData> navNodes;

    // ---- 材质分组 ----
    struct MaterialGroup {
        std::string name;
        uint32_t    indexOffset = 0;
        uint32_t    indexCount  = 0;
    };
    std::vector<MaterialGroup> materialGroups;

    // ---- 天空盒 ----
    std::string skyName = "sky_wasteland02";

    // ---- 逻辑节点 ----
    struct LogicNode {
        std::string eventName;
        std::string targetName;
        std::string inputName;
        float       delay = 0.0f;
        int         repeatCount = -1;
    };
    std::vector<LogicNode> logicNodes;
};