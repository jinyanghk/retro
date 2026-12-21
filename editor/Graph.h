#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <nlohmann/json.hpp>

namespace ax { namespace NodeEditor { struct EditorContext; } }

struct LogicNodeData {
    uint32_t    uid = 0;           // Stable runtime ID for NodeEditor
    std::string targetname;        // Primary key: entity properties["targetname"]
    uint64_t    entityId = 0;      // Helper: g_entities[i].m_id
    std::string classname;         // Cached entity classname for FGD lookup
    std::string name;              // Display title
    float       x = 0.0f, y = 0.0f;
    bool        selected = false;
    bool        posDirty = true;   // Push (x, y) to NodeEditor on next frame
    uint8_t     nodeType = 0;      // 0=Entity
};

struct LogicLinkData {
    uint32_t    uid = 0;           // Stable runtime ID for NodeEditor
    int         fromNodeIndex = 0; // Index into mNodes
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

    ~LogicGraphEditor();

    void AutoLayout();
    void DrawPanel();
    void SaveToJson(nlohmann::json& outJson) const;
    void LoadFromJson(const nlohmann::json& inJson);
    void AddEntityNode(int entityIndex);
    int  FindNodeByEntityIndex(int entityIndex) const;
    int  FindNodeByTargetname(const std::string& tname) const;

private:
    void EnsureContext();
    void DestroyContext();
    int  FindNodeByUid(uint32_t uid) const;
    int  FindLinkByUid(uint32_t uid) const;
    void RemoveNodeAt(int nodeIndex);
    void DrawNode(int nodeIndex);
    void HandleCreationAndDeletion();
    void DrawLinkInspector();

    ax::NodeEditor::EditorContext* m_context = nullptr;
    uint32_t m_nextUid = 1;
    int      m_selectedLink = -1;
    bool     m_requestNavigateAll = false;
    int      m_contextNodeIndex = -1;
    int      m_contextLinkIndex = -1;
};

extern LogicGraphEditor g_logicGraph;

void DrawGraphEditorPanel();