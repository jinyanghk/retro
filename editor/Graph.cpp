#include "Graph.h"
#include "Globals.h"
#include "Property.h"
#include "imgui.h"
#include "GraphEditor.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>

LogicGraphEditor g_logicGraph;

static const GdbClass* FindClassByTargetname(const std::string& tname) {
    if (tname.empty()) return nullptr;
    for (size_t i = 0; g_entities.size() > i; ++i) {
        auto it = g_entities[i].m_properties.find("targetname");
        if (it != g_entities[i].m_properties.end() && it->second == tname) {
            return Property::Instance().GetClass(g_entities[i].m_szName);
        }
    }
    return nullptr;
}

int LogicGraphEditor::FindNodeByEntityIndex(int entityIndex) const {
    if (entityIndex < 0 || entityIndex >= (int)g_entities.size()) return -1;
    uint64_t eid = g_entities[entityIndex].m_id;
    for (int i = 0; i < (int)mNodes.size(); ++i)
        if (mNodes[i].entityId == eid) return i;
    return -1;
}

int LogicGraphEditor::FindNodeByTargetname(const std::string& tname) const {
    if (tname.empty()) return -1;
    for (int i = 0; i < (int)mNodes.size(); ++i)
        if (mNodes[i].targetname == tname) return i;
    return -1;
}

// =========================================================================
// ImGuizmo::GraphEditor 适配器（不变）
// =========================================================================
class EditorGraphDelegate : public GraphEditor::Delegate {
public:
    static const char* s_inputNames[];
    static const char* s_outputNames[];

    const GraphEditor::Template mTemplates[1] = {
        {
            IM_COL32(160, 160, 180, 255),
            IM_COL32(100, 100, 140, 255),
            IM_COL32(110, 110, 150, 255),
            1, s_inputNames, nullptr,
            1, s_outputNames, nullptr
        }
    };

    bool AllowedLink(GraphEditor::NodeIndex from, GraphEditor::NodeIndex to) override {
        return from != to;
    }

    void SelectNode(GraphEditor::NodeIndex nodeIndex, bool selected) override {
        if (nodeIndex >= 0 && nodeIndex < (int)g_logicGraph.mNodes.size()) {
            g_logicGraph.mNodes[nodeIndex].selected = selected;
            if (selected) {
                // 尽量同步选中实体（按 targetname 找）
                const std::string& tname = g_logicGraph.mNodes[nodeIndex].targetname;
                for (int i = 0; i < (int)g_entities.size(); ++i) {
                    auto it = g_entities[i].m_properties.find("targetname");
                    if (it != g_entities[i].m_properties.end() && it->second == tname) {
                        g_iSelectedEntity = i;
                        g_iSelectedBrush = -1;
                        break;
                    }
                }
            }
        }
    }

    void MoveSelectedNodes(const ImVec2 delta) override {
        for (auto& node : g_logicGraph.mNodes) {
            if (node.selected) { node.x += delta.x; node.y += delta.y; }
        }
    }

    void AddLink(GraphEditor::NodeIndex inputNodeIndex, GraphEditor::SlotIndex,
                 GraphEditor::NodeIndex outputNodeIndex, GraphEditor::SlotIndex) override {
        for (const auto& link : g_logicGraph.mLinks)
            if (link.fromNodeIndex == inputNodeIndex && link.toNodeIndex == outputNodeIndex)
                return;

        LogicLinkData newLink;
        newLink.fromNodeIndex = inputNodeIndex;
        newLink.toNodeIndex   = outputNodeIndex;
        newLink.eventName     = "OnTrigger";
        newLink.inputName     = "Open";
        newLink.delay         = 0.0f;
        g_logicGraph.mLinks.push_back(newLink);
    }

    void DelLink(GraphEditor::LinkIndex linkIndex) override {
        if (linkIndex >= 0 && linkIndex < (int)g_logicGraph.mLinks.size())
            g_logicGraph.mLinks.erase(g_logicGraph.mLinks.begin() + linkIndex);
    }

    void RightClick(GraphEditor::NodeIndex nodeIndex, GraphEditor::SlotIndex, GraphEditor::SlotIndex) override {
        if (nodeIndex >= 0 && nodeIndex < (int)g_logicGraph.mNodes.size()) {
            auto& links = g_logicGraph.mLinks;
            links.erase(std::remove_if(links.begin(), links.end(), [&](const LogicLinkData& l) {
                return l.fromNodeIndex == nodeIndex || l.toNodeIndex == nodeIndex;
            }), links.end());
            for (auto& l : links) {
                if (l.fromNodeIndex > nodeIndex) l.fromNodeIndex--;
                if (l.toNodeIndex   > nodeIndex) l.toNodeIndex--;
            }
            g_logicGraph.mNodes.erase(g_logicGraph.mNodes.begin() + nodeIndex);
        }
    }

    void CustomDraw(ImDrawList* drawList, ImRect rectangle, GraphEditor::NodeIndex nodeIndex) override {
        if (nodeIndex < (int)g_logicGraph.mNodes.size()) {
            drawList->AddText(ImVec2(rectangle.Min.x + 8, rectangle.Min.y + 8),
                IM_COL32(255, 255, 255, 255), g_logicGraph.mNodes[nodeIndex].name.c_str());
        }
    }

    const size_t GetTemplateCount() override { return 1; }
    const GraphEditor::Template GetTemplate(GraphEditor::TemplateIndex) override { return mTemplates[0]; }
    const size_t GetNodeCount() override { return g_logicGraph.mNodes.size(); }
    const GraphEditor::Node GetNode(GraphEditor::NodeIndex index) override {
        const auto& n = g_logicGraph.mNodes[index];
        return GraphEditor::Node{
            n.name.c_str(), 0,
            ImRect(ImVec2(n.x, n.y), ImVec2(n.x + 180, n.y + 80)),
            n.selected
        };
    }
    const size_t GetLinkCount() override { return g_logicGraph.mLinks.size(); }
    const GraphEditor::Link GetLink(GraphEditor::LinkIndex index) override {
        GraphEditor::Link gl;
        gl.mInputNodeIndex  = g_logicGraph.mLinks[index].fromNodeIndex;
        gl.mOutputNodeIndex = g_logicGraph.mLinks[index].toNodeIndex;
        gl.mInputSlotIndex  = 0;
        gl.mOutputSlotIndex = 0;
        return gl;
    }
};

const char* EditorGraphDelegate::s_inputNames[] = { "In" };
const char* EditorGraphDelegate::s_outputNames[] = { "Out" };

static EditorGraphDelegate g_delegate;
static GraphEditor::Options g_options;
static GraphEditor::ViewState g_viewState;
static GraphEditor::FitOnScreen g_fit = GraphEditor::Fit_None;

// =========================================================================
// 主 UI 绘制
// =========================================================================
void LogicGraphEditor::DrawPanel() {
    if (!ImGui::Begin("Graph")) { ImGui::End(); return; }

    if (ImGui::Button("Fit All")) g_fit = GraphEditor::Fit_AllNodes;
    ImGui::SameLine();
    ImGui::TextDisabled("Right-click node to delete. Drag nodes to connect.");

    // 画布区域（留出下面 220px 给连线列表）
    float canvasH = ImGui::GetContentRegionAvail().y - 220.0f;
    if (canvasH < 80.0f) canvasH = 80.0f;
    ImGui::BeginChild("##GraphCanvas", ImVec2(0, canvasH), true);

    if (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete)) {
        for (int i = (int)mNodes.size() - 1; i >= 0; --i) {
            if (mNodes[i].selected) {
                mLinks.erase(std::remove_if(mLinks.begin(), mLinks.end(), [&](const LogicLinkData& l) {
                    return l.fromNodeIndex == i || l.toNodeIndex == i;
                }), mLinks.end());
                for (auto& l : mLinks) {
                    if (l.fromNodeIndex > i) l.fromNodeIndex--;
                    if (l.toNodeIndex   > i) l.toNodeIndex--;
                }
                mNodes.erase(mNodes.begin() + i);
            }
        }
        if (m_selectedLink >= (int)mLinks.size()) m_selectedLink = -1;
    }

    GraphEditor::Show(g_delegate, g_options, g_viewState, true, &g_fit);
    g_fit = GraphEditor::Fit_None;
    ImGui::EndChild();

    // ============ 连线列表 + 选中连线编辑 ============
    ImGui::Separator();
    ImGui::Text("Links (%zu)", mLinks.size());

    ImGui::BeginChild("##LinkList", ImVec2(0, 100), true);
    for (int i = 0; i < (int)mLinks.size(); ++i) {
        auto& l = mLinks[i];
        const char* fromName = (l.fromNodeIndex >= 0 && l.fromNodeIndex < (int)mNodes.size())
            ? mNodes[l.fromNodeIndex].targetname.c_str() : "?";
        const char* toName = (l.toNodeIndex >= 0 && l.toNodeIndex < (int)mNodes.size())
            ? mNodes[l.toNodeIndex].targetname.c_str() : "?";

        char label[256];
        snprintf(label, sizeof(label), "%s.%s -> %s.%s  [%.2fs]##L%d",
                 fromName, l.eventName.c_str(), toName, l.inputName.c_str(), l.delay, i);
        if (ImGui::Selectable(label, m_selectedLink == i)) {
            m_selectedLink = (m_selectedLink == i) ? -1 : i;
        }
    }
    ImGui::EndChild();

    if (m_selectedLink >= 0 && (int)mLinks.size() > m_selectedLink) {
        auto& l = mLinks[m_selectedLink];
        ImGui::Text("Selected Link:");
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete##link")) {
            mLinks.erase(mLinks.begin() + m_selectedLink);
            m_selectedLink = -1;
        } else {
            const GdbClass* srcCls = (l.fromNodeIndex >= 0 && (int)mNodes.size() > l.fromNodeIndex)
                ? FindClassByTargetname(mNodes[l.fromNodeIndex].targetname) : nullptr;
            const GdbClass* dstCls = (l.toNodeIndex >= 0 && (int)mNodes.size() > l.toNodeIndex)
                ? FindClassByTargetname(mNodes[l.toNodeIndex].targetname) : nullptr;

            if (srcCls && !srcCls->outputs.empty()) {
                ImGui::SetNextItemWidth(160.0f);
                if (ImGui::BeginCombo("##EventCombo", l.eventName.c_str())) {
                    for (const auto& o : srcCls->outputs) {
                        std::string item = o.name + " (" + o.type + ")";
                        if (ImGui::Selectable(item.c_str(), o.name == l.eventName)) {
                            l.eventName = o.name;
                        }
                        if (!o.description.empty() && ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", o.description.c_str());
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
            }
            char evBuf[64]; strncpy(evBuf, l.eventName.c_str(), 63); evBuf[63] = 0;
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::InputText("Event", evBuf, sizeof(evBuf))) l.eventName = evBuf;

            std::string paramType = "string";
            if (dstCls && !dstCls->inputs.empty()) {
                ImGui::SetNextItemWidth(160.0f);
                if (ImGui::BeginCombo("##InputCombo", l.inputName.c_str())) {
                    for (const auto& in : dstCls->inputs) {
                        std::string item = in.name + " (" + in.type + ")";
                        if (ImGui::Selectable(item.c_str(), in.name == l.inputName)) {
                            l.inputName = in.name;
                        }
                        if (!in.description.empty() && ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", in.description.c_str());
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                for (const auto& in : dstCls->inputs) {
                    if (in.name == l.inputName) { paramType = in.type; break; }
                }
            }
            char inBuf[64]; strncpy(inBuf, l.inputName.c_str(), 63); inBuf[63] = 0;
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::InputText("Input", inBuf, sizeof(inBuf))) l.inputName = inBuf;

            char paramBuf[128]; strncpy(paramBuf, l.param.c_str(), 127); paramBuf[127] = 0;
            std::string paramLabel = "Param (" + paramType + ")";
            ImGui::SetNextItemWidth(180.0f);
            if (ImGui::InputText(paramLabel.c_str(), paramBuf, sizeof(paramBuf))) l.param = paramBuf;

            ImGui::DragFloat("Delay (s)", &l.delay, 0.05f, 0.0f, 60.0f, "%.2f");
        }
    }

    ImGui::End();
}

// =========================================================================
// 序列化
// =========================================================================
void LogicGraphEditor::SaveToJson(nlohmann::json& outJson) const {
    // 新格式：{ "nodes": [{targetname,x,y}], "links": [{source,target,event,input,delay}] }
    outJson = nlohmann::json::object();

    nlohmann::json jnodes = nlohmann::json::array();
    for (const auto& n : mNodes) {
        nlohmann::json jn;
        jn["targetname"] = n.targetname;
        jn["x"] = n.x;
        jn["y"] = n.y;
        jnodes.push_back(jn);
    }
    outJson["nodes"] = jnodes;

    nlohmann::json jlinks = nlohmann::json::array();
    for (const auto& link : mLinks) {
        if (link.fromNodeIndex < 0 || link.fromNodeIndex >= (int)mNodes.size()) continue;
        if (link.toNodeIndex   < 0 || link.toNodeIndex   >= (int)mNodes.size()) continue;
        nlohmann::json j;
        j["source"] = mNodes[link.fromNodeIndex].targetname;
        j["target"] = mNodes[link.toNodeIndex].targetname;
        j["event"]  = link.eventName;
        j["input"]  = link.inputName;
        j["param"] = link.param;
        j["delay"]  = link.delay;
        jlinks.push_back(j);
    }
    outJson["links"] = jlinks;
}

void LogicGraphEditor::LoadFromJson(const nlohmann::json& inJson) {
    mNodes.clear();
    mLinks.clear();
    m_selectedLink = -1;

    if (inJson.is_array()) {
        // 旧格式：只有 links 数组 → 从连线反推节点，网格布局
        std::set<std::string> involvedTargets;
        for (const auto& jl : inJson) {
            if (jl.contains("target")) involvedTargets.insert(jl["target"].get<std::string>());
            if (jl.contains("source")) involvedTargets.insert(jl["source"].get<std::string>());
        }
        std::map<std::string, int> targetToNodeIdx;
        for (int i = 0; i < (int)g_entities.size(); ++i) {
            auto& e = g_entities[i];
            auto it = e.m_properties.find("targetname");
            if (it == e.m_properties.end()) continue;
            const std::string& tname = it->second;
            if (tname.empty() || involvedTargets.count(tname) == 0) continue;

            LogicNodeData newNode;
            newNode.targetname = tname;
            newNode.entityId   = e.m_id;
            newNode.name       = e.m_szName + " [" + tname + "]";
            newNode.x = 100.0f + (mNodes.size() % 3) * 200.0f;
            newNode.y = 100.0f + (mNodes.size() / 3) * 150.0f;
            targetToNodeIdx[tname] = (int)mNodes.size();
            mNodes.push_back(newNode);
        }
        for (const auto& jl : inJson) {
            std::string targetName = jl.value("target", "");
            std::string sourceName = jl.value("source", "");
            if (!targetToNodeIdx.count(targetName) || !targetToNodeIdx.count(sourceName)) continue;
            LogicLinkData link;
            link.fromNodeIndex = targetToNodeIdx[sourceName];
            link.toNodeIndex   = targetToNodeIdx[targetName];
            link.eventName = jl.value("event", "OnTrigger");
            link.inputName = jl.value("input", "Open");
            link.param = jl.value("param", "");
            link.delay     = jl.value("delay", 0.0f);
            mLinks.push_back(link);
        }
        return;
    }

    // 新格式：{ nodes, links }
    if (!inJson.is_object()) return;

    std::map<std::string, int> targetToNodeIdx;
    if (inJson.contains("nodes") && inJson["nodes"].is_array()) {
        for (const auto& jn : inJson["nodes"]) {
            std::string tname = jn.value("targetname", "");
            if (tname.empty()) continue;
            LogicNodeData node;
            node.targetname = tname;
            node.x = jn.value("x", 0.0f);
            node.y = jn.value("y", 0.0f);
            // 查 g_entities 补 entityId/name
            for (int i = 0; i < (int)g_entities.size(); ++i) {
                auto it = g_entities[i].m_properties.find("targetname");
                if (it != g_entities[i].m_properties.end() && it->second == tname) {
                    node.entityId = g_entities[i].m_id;
                    node.name = g_entities[i].m_szName + " [" + tname + "]";
                    break;
                }
            }
            if (node.name.empty()) node.name = "[" + tname + "]";
            targetToNodeIdx[tname] = (int)mNodes.size();
            mNodes.push_back(node);
        }
    }

    if (inJson.contains("links") && inJson["links"].is_array()) {
        for (const auto& jl : inJson["links"]) {
            std::string targetName = jl.value("target", "");
            std::string sourceName = jl.value("source", "");
            auto itFrom = targetToNodeIdx.find(sourceName);
            auto itTo   = targetToNodeIdx.find(targetName);
            if (itFrom == targetToNodeIdx.end() || itTo == targetToNodeIdx.end()) {
                // 连线涉及的节点不在 nodes 里（可能被删了）→ 跳过
                continue;
            }
            LogicLinkData link;
            link.fromNodeIndex = itFrom->second;
            link.toNodeIndex   = itTo->second;
            link.eventName = jl.value("event", "OnTrigger");
            link.inputName = jl.value("input", "Open");
            link.param = jl.value("param", "");
            link.delay     = jl.value("delay", 0.0f);
            mLinks.push_back(link);
        }
    }
}

void LogicGraphEditor::AddEntityNode(int entityIndex) {
    if (entityIndex < 0 || entityIndex >= (int)g_entities.size()) return;
    if (FindNodeByEntityIndex(entityIndex) >= 0) return;

    auto& e = g_entities[entityIndex];
    auto it = e.m_properties.find("targetname");
    if (it == e.m_properties.end() || it->second.empty()) {
        printf("[Graph] Entity has no targetname, cannot add\n");
        return;
    }
    if (e.m_szName == "worldspawn") return;

    LogicNodeData newNode;
    newNode.targetname = it->second;
    newNode.entityId   = e.m_id;
    newNode.name       = e.m_szName + " [" + it->second + "]";
    newNode.x = 100.0f + (mNodes.size() % 3) * 200.0f;
    newNode.y = 100.0f + (mNodes.size() / 3) * 150.0f;
    mNodes.push_back(newNode);
}

void DrawGraphEditorPanel() {
    g_logicGraph.DrawPanel();
}