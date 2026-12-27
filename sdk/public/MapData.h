// sdk/public/MapData.h
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include "MapFormat.h"    // LumpDir / LumpString / 底层记录

// 碰撞网格的只读视图。
// 契约：verts 为 tightly packed 的 pos3 数据，stride = 3。
// 消费者：Physics::CreateStaticMesh —— 唯一合法消费者。
// ⚠️ 永远不要用渲染网格（stride 11）构造本结构。
struct CollisionMeshView {
    const float*    verts   = nullptr;
    const uint32_t* indices = nullptr;
    uint32_t        nv      = 0;
    uint32_t        ni      = 0;

    static constexpr int kVertStride = 3;

    bool IsEmpty() const { return nv == 0 || ni < 3 || verts == nullptr || indices == nullptr; }
};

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
        std::string sourceName;   // 👈 新增
        std::string targetName;
        std::string inputName;
        std::string param;
        float       delay = 0.0f;
        int         repeatCount = -1;
        uint8_t     nodeType = 0; // 👈 新增
        uint32_t    sourceEntityId = 0; // Runtime instance binding (0 = match by sourceName)
    };
    std::vector<LogicNode> logicNodes;

    // ---- 静态道具（prop_static）----
    struct StaticProp {
        glm::vec3   origin{0.0f};
        glm::vec3   angles{0.0f};
        std::string model;
    };
    std::vector<StaticProp> staticProps;    
};