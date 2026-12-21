#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <nlohmann/json.hpp>

// 节点数据：以 targetname 为主键（不再依赖不稳定的 entityIndex）
struct LogicNodeData {
    std::string targetname;    // 主键：实体 properties["targetname"]
    uint64_t    entityId = 0;  // 辅助：editor 内部定位（g_entities[i].m_id）
    std::string name;          // 显示标题
    float x = 0.0f, y = 0.0f;
    bool  selected = false;
    uint8_t nodeType = 0;      // 0=Entity（预留 1=Condition, 2=Delay）
};

// 连线数据
struct LogicLinkData {
    int         fromNodeIndex = 0;   // mNodes 索引
    int         toNodeIndex   = 0;
    std::string eventName     = "OnTrigger";
    std::string inputName     = "Open";
    std::string param         = "";
    float       delay         = 0.0f;
};

class LogicGraphEditor {
public:
    std::vector<LogicNodeData> mNodes;
    std::vector<LogicLinkData> mLinks;
    bool m_bHideUnconnected = true;

    void DrawPanel();
    void SaveToJson(nlohmann::json& outJson) const;
    void LoadFromJson(const nlohmann::json& inJson);
    void AddEntityNode(int entityIndex);
    int  FindNodeByEntityIndex(int entityIndex) const;

    // 新增：按 targetname 查节点
    int  FindNodeByTargetname(const std::string& tname) const;

private:
    int  m_selectedLink = -1;   // 连线列表里选中的行
};

extern LogicGraphEditor g_logicGraph;

void DrawGraphEditorPanel();
