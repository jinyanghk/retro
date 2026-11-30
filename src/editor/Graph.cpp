#include "Graph.h"
#include "Globals.h"
#include "imgui.h"
#include "GraphEditor.h" // 你原来的 ImGuizmo 扩展库
#include <algorithm>
#include <cstring>

LogicGraphEditor g_logicGraph;

int LogicGraphEditor::FindNodeByEntityIndex(int entityIndex) const {
    for (int i = 0; i < (int)mNodes.size(); ++i) {
        if (mNodes[i].entityIndex == entityIndex) return i;
    }
    return -1;
}

// =========================================================================
// ImGuizmo::GraphEditor 适配器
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
                g_iSelectedEntity = g_logicGraph.mNodes[nodeIndex].entityIndex;
                g_iSelectedBrush = -1;
            }
        }
    }

    void MoveSelectedNodes(const ImVec2 delta) override {
        for (auto& node : g_logicGraph.mNodes) {
            if (node.selected) {
                node.x += delta.x;
                node.y += delta.y;
            }
        }
    }

    void AddLink(GraphEditor::NodeIndex inputNodeIndex, GraphEditor::SlotIndex inputSlotIndex,
                 GraphEditor::NodeIndex outputNodeIndex, GraphEditor::SlotIndex outputSlotIndex) override {
        
        // 检查是否已经存在相同的连线（防止重复连）
        for (const auto& link : g_logicGraph.mLinks) {
            if (link.fromNodeIndex == inputNodeIndex && link.toNodeIndex == outputNodeIndex) {
                return; 
            }
        }

        LogicLinkData newLink;
        newLink.fromNodeIndex = inputNodeIndex;
        newLink.toNodeIndex = outputNodeIndex;
        newLink.eventName = "OnTrigger"; // 默认事件
        newLink.inputName = "Open";      // 默认动作

        g_logicGraph.mLinks.push_back(newLink);
    }

    void DelLink(GraphEditor::LinkIndex linkIndex) override {
        if (linkIndex >= 0 && linkIndex < (int)g_logicGraph.mLinks.size()) {
            g_logicGraph.mLinks.erase(g_logicGraph.mLinks.begin() + linkIndex);
        }
    }

    void RightClick(GraphEditor::NodeIndex nodeIndex, GraphEditor::SlotIndex slotIndexInput, GraphEditor::SlotIndex outputSlotIndex) override {
        // 右键从画布上移除节点
        if (nodeIndex >= 0 && nodeIndex < (int)g_logicGraph.mNodes.size()) {
            int entityIdx = g_logicGraph.mNodes[nodeIndex].entityIndex;
            
            // 1. 删除与这个节点相关的所有连线
            auto& links = g_logicGraph.mLinks;
            links.erase(std::remove_if(links.begin(), links.end(), [&](const LogicLinkData& l) {
                return l.fromNodeIndex == nodeIndex || l.toNodeIndex == nodeIndex;
            }), links.end());

            // 2. 修正其他连线的索引（因为节点被删了，数组会前移）
            for (auto& l : links) {
                if (l.fromNodeIndex > nodeIndex) l.fromNodeIndex--;
                if (l.toNodeIndex > nodeIndex) l.toNodeIndex--;
            }

            // 3. 删除节点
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
    const GraphEditor::Template GetTemplate(GraphEditor::TemplateIndex index) override { return mTemplates[0]; }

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
        gl.mInputNodeIndex = g_logicGraph.mLinks[index].fromNodeIndex;
        gl.mOutputNodeIndex = g_logicGraph.mLinks[index].toNodeIndex;
        gl.mInputSlotIndex = 0;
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

    ImGui::BeginChild("##GraphCanvas", ImVec2(0, 0), true);
    
    // 👈 用键盘 Delete 键删除选中节点
    if (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete)) {
        for (int i = (int)mNodes.size() - 1; i >= 0; --i) {
            if (mNodes[i].selected) {
                // 删连线
                mLinks.erase(std::remove_if(mLinks.begin(), mLinks.end(), [&](const LogicLinkData& l) {
                    return l.fromNodeIndex == i || l.toNodeIndex == i;
                }), mLinks.end());
                
                // 修索引
                for (auto& l : mLinks) {
                    if (l.fromNodeIndex > i) l.fromNodeIndex--;
                    if (l.toNodeIndex > i) l.toNodeIndex--;
                }
                mNodes.erase(mNodes.begin() + i);
            }
        }
    }

    GraphEditor::Show(g_delegate, g_options, g_viewState, true, &g_fit);

    g_fit = GraphEditor::Fit_None;
    ImGui::EndChild();

    ImGui::End();
}

void LogicGraphEditor::SaveToJson(nlohmann::json& outJson) const {
    outJson = nlohmann::json::array();
    for (const auto& link : mLinks) {
        nlohmann::json j;
        // 👈 必须加上 source，否则无法恢复！
        j["source"] = g_entities[mNodes[link.fromNodeIndex].entityIndex].m_properties["targetname"];
        j["target"] = g_entities[mNodes[link.toNodeIndex].entityIndex].m_properties["targetname"];
        j["event"]  = link.eventName;
        j["input"]  = link.inputName;
        j["delay"]  = 0.0f;
        outJson.push_back(j);
    }
}

void LogicGraphEditor::LoadFromJson(const nlohmann::json& inJson) {
    mNodes.clear();
    mLinks.clear();
    
    if (!inJson.is_array()) return;

    // 1. 先遍历 JSON，把所有涉及的 targetname 找出来
    std::set<std::string> involvedTargets;
    for (const auto& jl : inJson) {
        if (jl.contains("target")) involvedTargets.insert(jl["target"].get<std::string>());
        if (jl.contains("source")) involvedTargets.insert(jl["source"].get<std::string>()); 
    }

    // 2. 遍历世界里的所有实体，把涉及的实体重新建节点
    std::map<std::string, int> targetToNodeIdx;
    for (int i = 0; i < (int)g_entities.size(); ++i) {
        auto& e = g_entities[i];
        std::string tname = "";
        auto it = e.m_properties.find("targetname");
        if (it != e.m_properties.end()) tname = it->second;

        if (!tname.empty() && involvedTargets.count(tname) > 0) {
            LogicNodeData newNode;
            newNode.entityIndex = i;
            newNode.name = e.m_szName + " [" + tname + "]";
            newNode.x = 100.0f + (mNodes.size() % 3) * 200.0f;
            newNode.y = 100.0f + (mNodes.size() / 3) * 150.0f;
            newNode.selected = false;
            
            targetToNodeIdx[tname] = (int)mNodes.size();
            mNodes.push_back(newNode);
        }
    }

    // 3. 重建连线
    for (const auto& jl : inJson) {
        std::string targetName = jl.value("target", "");
        std::string sourceName = jl.value("source", ""); 
        
        if (targetToNodeIdx.count(targetName) && targetToNodeIdx.count(sourceName)) {
            int fromIdx = targetToNodeIdx[sourceName];
            int toIdx = targetToNodeIdx[targetName]; // 👈 这里就是刚才报错的地方，确认变量名一致
            
            LogicLinkData link;
            link.fromNodeIndex = fromIdx;
            link.toNodeIndex = toIdx;
            link.eventName = jl.value("event", "OnTrigger");
            link.inputName = jl.value("input", "Open");
            mLinks.push_back(link);
        }
    }
}

void DrawGraphEditorPanel() {
    g_logicGraph.DrawPanel();
}

void LogicGraphEditor::AddEntityNode(int entityIndex) {
    if (entityIndex < 0 || entityIndex >= (int)g_entities.size()) return;
    if (FindNodeByEntityIndex(entityIndex) >= 0) return; // 已经存在了

    auto& e = g_entities[entityIndex];
    std::string tname = "";
    auto it = e.m_properties.find("targetname");
    if (it != e.m_properties.end()) tname = it->second;
    if (tname.empty() || e.m_szName == "worldspawn") return; // 没名字的实体没意义

    LogicNodeData newNode;
    newNode.entityIndex = entityIndex;
    newNode.name = e.m_szName + " [" + tname + "]";
    newNode.x = 100.0f + (mNodes.size() % 3) * 200.0f;
    newNode.y = 100.0f + (mNodes.size() / 3) * 150.0f;
    newNode.selected = false;
    mNodes.push_back(newNode);
}