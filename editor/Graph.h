#pragma once

#include "Property.h"

#include <string>
#include <vector>
#include <cstdint>
#include <nlohmann/json.hpp>

namespace ax { namespace NodeEditor { struct EditorContext; } }

enum class GraphScopeMode : int {
    Selected1Hop = 0,
    Selected2Hop = 1,
    FullMap      = 2
};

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
    std::vector<std::string> extraOutPins; // Unconnected pins explicitly revealed via '+ Out'
    std::vector<std::string> extraInPins;  // Unconnected pins explicitly revealed via '+ In'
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
    bool m_bShowUnusedPins  = false;
    GraphScopeMode m_scopeMode = GraphScopeMode::Selected1Hop;

    ~LogicGraphEditor();

    void AutoLayout();
    void DrawPanel();
    void SaveToJson(nlohmann::json& outJson) const;
    void LoadFromJson(const nlohmann::json& inJson);
    void AddEntityNode(int entityIndex);
    int  EnsureEntityNode(int entityIndex);
    int  FindNodeByEntityIndex(int entityIndex) const;
    int  FindNodeByTargetname(const std::string& tname) const;
    void RemoveLinkAt(int linkIndex);

private:
    struct FrameNodeCache {
        const GdbClass* cls = nullptr;
        bool resolved = false;
        std::vector<std::string> inPins;
        std::vector<std::string> outPins;
    };

    void EnsureContext();
    void DestroyContext();
    int  FindNodeByUid(uint32_t uid) const;
    int  FindLinkByUid(uint32_t uid) const;
    void RemoveNodeAt(int nodeIndex);
    void BuildFrameCache(std::vector<FrameNodeCache>& cache) const;
    std::vector<bool> ComputeVisibleNodeMask() const;
    void DrawNode(int nodeIndex, FrameNodeCache& nodeCache);
    void HandleCreationAndDeletion(const std::vector<FrameNodeCache>& cache);
    void DrawLinkInspector();

    ax::NodeEditor::EditorContext* m_context = nullptr;
    uint32_t m_nextUid = 1;
    int      m_selectedLink = -1;
    bool     m_requestNavigateAll = false;
    int      m_contextNodeIndex = -1;
    int      m_contextLinkIndex = -1;
    uint64_t m_lastScopedEntityId = 0;
};

extern LogicGraphEditor g_logicGraph;

void DrawGraphEditorPanel();
