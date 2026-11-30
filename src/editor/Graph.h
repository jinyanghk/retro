#pragma once
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// 节点数据：独立于编辑器里的 CEntity
struct LogicNodeData {
    int entityIndex;       // 对应 g_entities 的索引，用于快速查找
    std::string name;      // 节点标题
    float x, y;            // 画布坐标
    bool selected;
};

// 连线数据
struct LogicLinkData {
    int fromNodeIndex;     // 从哪个节点连出
    int toNodeIndex;       // 连到哪个节点
    std::string eventName; // 触发事件 (默认 "OnTrigger")
    std::string inputName; // 执行输入 (默认 "Open")
};

class LogicGraphEditor {
public:
    std::vector<LogicNodeData> mNodes;
    std::vector<LogicLinkData> mLinks;
    bool m_bHideUnconnected = true; // 暂留，新架构下主要用于控制左侧列表的显示

    void DrawPanel();
    void SaveToJson(nlohmann::json& outJson) const;
    void LoadFromJson(const nlohmann::json& inJson);
    // 传入实体索引，如果没在画布上，就加进来
    void AddEntityNode(int entityIndex);

    // 辅助：根据实体索引查找节点在 mNodes 里的位置，找不到返回 -1
    int FindNodeByEntityIndex(int entityIndex) const;
};

extern LogicGraphEditor g_logicGraph;

void DrawGraphEditorPanel();