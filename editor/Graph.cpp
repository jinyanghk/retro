#include "Graph.h"
#include "Globals.h"
#include "Property.h"
#include "imgui.h"
#include <imgui_node_editor.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <queue>
#include <unordered_map>

namespace ed = ax::NodeEditor;

LogicGraphEditor g_logicGraph;

namespace
{

    enum class IdTag : uint64_t
    {
        Node = 1ULL << 60,
        OutputPin = 2ULL << 60,
        InputPin = 3ULL << 60,
        Link = 4ULL << 60,
    };

    constexpr uint64_t kTagMask = 0xFULL << 60;
    constexpr uint64_t kUidMask = 0x00000FFFFFFFF000ULL;
    constexpr uint64_t kSlotMask = 0x0000000000000FFFULL;

    inline ed::NodeId MakeNodeId(uint32_t nodeUid)
    {
        return ed::NodeId(static_cast<uintptr_t>(static_cast<uint64_t>(IdTag::Node) | nodeUid));
    }

    inline ed::PinId MakeOutputPinId(uint32_t nodeUid, uint16_t slot)
    {
        uint64_t raw = static_cast<uint64_t>(IdTag::OutputPin) | (static_cast<uint64_t>(nodeUid) << 12) | (slot & kSlotMask);
        return ed::PinId(static_cast<uintptr_t>(raw));
    }

    inline ed::PinId MakeInputPinId(uint32_t nodeUid, uint16_t slot)
    {
        uint64_t raw = static_cast<uint64_t>(IdTag::InputPin) | (static_cast<uint64_t>(nodeUid) << 12) | (slot & kSlotMask);
        return ed::PinId(static_cast<uintptr_t>(raw));
    }

    inline ed::LinkId MakeLinkId(uint32_t linkUid)
    {
        return ed::LinkId(static_cast<uintptr_t>(static_cast<uint64_t>(IdTag::Link) | linkUid));
    }

    inline bool DecodePinId(ed::PinId id, bool &outIsOutput, uint32_t &outNodeUid, uint16_t &outSlot)
    {
        uint64_t raw = static_cast<uint64_t>(id.Get());
        uint64_t tag = raw & kTagMask;
        if (tag == static_cast<uint64_t>(IdTag::OutputPin))
        {
            outIsOutput = true;
        }
        else if (tag == static_cast<uint64_t>(IdTag::InputPin))
        {
            outIsOutput = false;
        }
        else
        {
            return false;
        }
        outNodeUid = static_cast<uint32_t>((raw & kUidMask) >> 12);
        outSlot = static_cast<uint16_t>(raw & kSlotMask);
        return true;
    }

    inline uint32_t DecodeNodeUid(ed::NodeId id)
    {
        uint64_t raw = static_cast<uint64_t>(id.Get());
        if ((raw & kTagMask) != static_cast<uint64_t>(IdTag::Node))
            return 0;
        return static_cast<uint32_t>(raw & 0xFFFFFFFFULL);
    }

    inline uint32_t DecodeLinkUid(ed::LinkId id)
    {
        uint64_t raw = static_cast<uint64_t>(id.Get());
        if ((raw & kTagMask) != static_cast<uint64_t>(IdTag::Link))
            return 0;
        return static_cast<uint32_t>(raw & 0xFFFFFFFFULL);
    }

    const GdbClass *ResolveNodeClass(const LogicNodeData &node, const CEntity **outEnt = nullptr)
    {
        const CEntity *found = nullptr;
        if (!node.targetname.empty())
        {
            for (const auto &e : g_entities)
            {
                auto it = e.m_properties.find("targetname");
                if (it != e.m_properties.end() && it->second == node.targetname)
                {
                    found = &e;
                    break;
                }
            }
        }
        if (!found && node.entityId != 0)
        {
            for (const auto &e : g_entities)
            {
                if (e.m_id == node.entityId)
                {
                    found = &e;
                    break;
                }
            }
        }
        if (outEnt)
            *outEnt = found;

        std::string clsName = found ? found->m_szName : node.classname;
        if (clsName.empty())
            return nullptr;
        return Property::Instance().GetClass(clsName);
    }

    void DrawPinIcon(bool isOutput, bool isConnected, ImU32 color)
    {
        ImVec2 size(12.0f, 12.0f);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::Dummy(size);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        ImVec2 center(p.x + size.x * 0.5f, p.y + size.y * 0.5f);

        if (isOutput)
        {
            ImVec2 pts[4] = {
                ImVec2(p.x + 2.0f, p.y + 1.5f),
                ImVec2(p.x + 10.5f, center.y),
                ImVec2(p.x + 2.0f, p.y + 10.5f),
                ImVec2(p.x + 4.0f, center.y)};
            if (isConnected)
                dl->AddConvexPolyFilled(pts, 4, color);
            else
                dl->AddPolyline(pts, 4, color, ImDrawFlags_Closed, 1.5f);
        }
        else
        {
            if (isConnected)
                dl->AddCircleFilled(center, 4.5f, color, 12);
            else
                dl->AddCircle(center, 4.5f, color, 12, 1.5f);
        }
    }

} // namespace

LogicGraphEditor::~LogicGraphEditor()
{
    DestroyContext();
}

void LogicGraphEditor::EnsureContext()
{
    if (m_context)
        return;

    ed::Config config;
    config.SettingsFile = nullptr;
    config.NavigateButtonIndex = 2;
    m_context = ed::CreateEditor(&config);

    ed::SetCurrentEditor(m_context);
    ed::Style &style = ed::GetStyle();
    style.NodeRounding = 4.0f;
    style.NodePadding = ImVec4(8, 6, 8, 6);
    style.PinRounding = 2.0f;
    style.SourceDirection = ImVec2(1.0f, 0.0f);
    style.TargetDirection = ImVec2(-1.0f, 0.0f);
    style.LinkStrength = 80.0f;
    style.Colors[ed::StyleColor_Bg] = ImColor(24, 26, 30, 255);
    style.Colors[ed::StyleColor_Grid] = ImColor(48, 52, 60, 120);
    style.Colors[ed::StyleColor_NodeBg] = ImColor(34, 37, 43, 240);
    style.Colors[ed::StyleColor_NodeBorder] = ImColor(75, 82, 95, 255);
    style.Colors[ed::StyleColor_HovNodeBorder] = ImColor(120, 175, 255, 255);
    style.Colors[ed::StyleColor_SelNodeBorder] = ImColor(255, 190, 60, 255);
    ed::SetCurrentEditor(nullptr);
}

void LogicGraphEditor::DestroyContext()
{
    if (m_context)
    {
        ed::DestroyEditor(m_context);
        m_context = nullptr;
    }
}

void LogicGraphEditor::BuildFrameCache(std::vector<FrameNodeCache> &cache) const
{
    const size_t N = mNodes.size();
    cache.assign(N, {});

    std::unordered_map<std::string, const CEntity *> byTargetname;
    std::unordered_map<uint64_t, const CEntity *> byId;
    byTargetname.reserve(g_entities.size());
    byId.reserve(g_entities.size());

    for (const auto &e : g_entities)
    {
        byId[e.m_id] = &e;
        auto it = e.m_properties.find("targetname");
        if (it != e.m_properties.end() && !it->second.empty())
        {
            byTargetname.emplace(it->second, &e);
        }
    }

    for (size_t i = 0; i < N; ++i)
    {
        const auto &node = mNodes[i];
        const CEntity *found = nullptr;
        if (!node.targetname.empty())
        {
            auto it = byTargetname.find(node.targetname);
            if (it != byTargetname.end())
                found = it->second;
        }
        if (!found && node.entityId != 0)
        {
            auto it = byId.find(node.entityId);
            if (it != byId.end())
                found = it->second;
        }

        cache[i].resolved = (found != nullptr);
        std::string clsName = found ? found->m_szName : node.classname;
        cache[i].cls = clsName.empty() ? nullptr : Property::Instance().GetClass(clsName);

        auto &inPins = cache[i].inPins;
        auto &outPins = cache[i].outPins;

        if (m_bShowUnusedPins && cache[i].cls)
        {
            for (const auto &inp : cache[i].cls->inputs)
                inPins.push_back(inp.name);
            for (const auto &out : cache[i].cls->outputs)
                outPins.push_back(out.name);
        }
        else
        {
            for (const auto &name : node.extraInPins)
            {
                if (std::find(inPins.begin(), inPins.end(), name) == inPins.end())
                    inPins.push_back(name);
            }
            for (const auto &name : node.extraOutPins)
            {
                if (std::find(outPins.begin(), outPins.end(), name) == outPins.end())
                    outPins.push_back(name);
            }
        }
    }

    for (const auto &link : mLinks)
    {
        if (link.fromNodeIndex >= 0 && static_cast<size_t>(link.fromNodeIndex) < N && !link.eventName.empty())
        {
            auto &outPins = cache[link.fromNodeIndex].outPins;
            if (std::find(outPins.begin(), outPins.end(), link.eventName) == outPins.end())
            {
                outPins.push_back(link.eventName);
            }
        }
        if (link.toNodeIndex >= 0 && static_cast<size_t>(link.toNodeIndex) < N && !link.inputName.empty())
        {
            auto &inPins = cache[link.toNodeIndex].inPins;
            if (std::find(inPins.begin(), inPins.end(), link.inputName) == inPins.end())
            {
                inPins.push_back(link.inputName);
            }
        }
    }

    for (size_t i = 0; i < N; ++i)
    {
        if (cache[i].inPins.empty())
        {
            if (cache[i].cls && !cache[i].cls->inputs.empty())
                cache[i].inPins.push_back(cache[i].cls->inputs[0].name);
            else
                cache[i].inPins.push_back("Trigger");
        }
        if (cache[i].outPins.empty())
        {
            if (cache[i].cls && !cache[i].cls->outputs.empty())
                cache[i].outPins.push_back(cache[i].cls->outputs[0].name);
            else
                cache[i].outPins.push_back("OnTrigger");
        }
    }
}

std::vector<bool> LogicGraphEditor::ComputeVisibleNodeMask() const
{
    const size_t N = mNodes.size();
    std::vector<bool> visible(N, false);
    if (N == 0)
        return visible;

    if (m_scopeMode == GraphScopeMode::FullMap)
    {
        if (!m_bHideUnconnected)
        {
            std::fill(visible.begin(), visible.end(), true);
            return visible;
        }
        for (const auto &link : mLinks)
        {
            if (link.fromNodeIndex >= 0 && static_cast<size_t>(link.fromNodeIndex) < N)
                visible[link.fromNodeIndex] = true;
            if (link.toNodeIndex >= 0 && static_cast<size_t>(link.toNodeIndex) < N)
                visible[link.toNodeIndex] = true;
        }
        return visible;
    }

    int focusIdx = -1;
    if (g_iSelectedEntity >= 0 && static_cast<size_t>(g_iSelectedEntity) < g_entities.size())
    {
        focusIdx = FindNodeByEntityIndex(g_iSelectedEntity);
    }
    if (focusIdx < 0)
        return visible;

    int maxHops = (m_scopeMode == GraphScopeMode::Selected1Hop) ? 1 : 2;
    std::vector<int> dist(N, -1);
    std::queue<int> q;
    dist[focusIdx] = 0;
    visible[focusIdx] = true;
    q.push(focusIdx);

    while (!q.empty())
    {
        int u = q.front();
        q.pop();
        if (dist[u] >= maxHops)
            continue;

        for (const auto &link : mLinks)
        {
            int neighbor = -1;
            if (link.fromNodeIndex == u)
                neighbor = link.toNodeIndex;
            else if (link.toNodeIndex == u)
                neighbor = link.fromNodeIndex;
            if (neighbor >= 0 && static_cast<size_t>(neighbor) < N && dist[neighbor] == -1)
            {
                dist[neighbor] = dist[u] + 1;
                visible[neighbor] = true;
                q.push(neighbor);
            }
        }
    }
    return visible;
}

void LogicGraphEditor::DrawNode(int nodeIndex, FrameNodeCache &nodeCache)
{
    LogicNodeData &node = mNodes[nodeIndex];
    if (node.uid == 0)
        node.uid = m_nextUid++;

    ed::NodeId nodeId = MakeNodeId(node.uid);

    if (node.posDirty)
    {
        ed::SetNodePosition(nodeId, ImVec2(node.x, node.y));
        node.posDirty = false;
    }

    const GdbClass *cls = nodeCache.cls;
    const auto &inputPins = nodeCache.inPins;
    const auto &outputPins = nodeCache.outPins;

    std::string title = !node.targetname.empty() ? node.targetname : node.name;
    if (title.empty())
        title = !node.classname.empty() ? node.classname : "Entity";

    bool isFocused = (g_iSelectedEntity >= 0 &&
                      static_cast<size_t>(g_iSelectedEntity) < g_entities.size() &&
                      FindNodeByEntityIndex(g_iSelectedEntity) == nodeIndex);

    ImU32 headerColor = IM_COL32(55, 95, 145, 255);
    if (isFocused)
    {
        headerColor = IM_COL32(210, 150, 35, 255);
    }
    else if (node.classname.rfind("logic_", 0) == 0)
    {
        headerColor = IM_COL32(48, 122, 74, 255);
    }
    else if (node.classname.rfind("trigger_", 0) == 0)
    {
        headerColor = IM_COL32(150, 92, 36, 255);
    }
    else if (node.classname.rfind("func_", 0) == 0)
    {
        headerColor = IM_COL32(62, 108, 152, 255);
    }
    else if (!nodeCache.resolved)
    {
        headerColor = IM_COL32(120, 48, 48, 255);
    }

    ed::BeginNode(nodeId);
    ImGui::PushID(static_cast<int>(node.uid));

    // --- Header ---
    ImVec2 headerMin = ImGui::GetCursorScreenPos();
    ImGui::BeginGroup();
    ImGui::TextUnformatted(title.c_str());
    if (!node.classname.empty() && node.classname != title)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.68f, 0.72f, 0.78f, 1.0f));
        ImGui::SetWindowFontScale(0.85f);
        ImGui::TextUnformatted(node.classname.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopStyleColor();
    }
    ImGui::EndGroup();

    ImVec2 headerMax = ImGui::GetItemRectMax();
    float minHeaderWidth = 170.0f;
    if (headerMax.x - headerMin.x < minHeaderWidth)
    {
        headerMax.x = headerMin.x + minHeaderWidth;
    }

    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(
        ImVec2(headerMin.x - 4.0f, headerMax.y + 2.0f),
        ImVec2(headerMax.x + 4.0f, headerMax.y + 4.5f),
        headerColor, 1.0f);
    ImGui::Dummy(ImVec2(headerMax.x - headerMin.x, 5.0f));

    // --- Body: Left Inputs | Right Outputs ---
    ImGui::BeginGroup();
    for (uint16_t i = 0; i < static_cast<uint16_t>(inputPins.size()); ++i)
    {
        const std::string &inpName = inputPins[i];
        bool connected = false;
        for (const auto &link : mLinks)
        {
            if (link.toNodeIndex == nodeIndex && link.inputName == inpName)
            {
                connected = true;
                break;
            }
        }

        ed::PinId pinId = MakeInputPinId(node.uid, i);
        ed::BeginPin(pinId, ed::PinKind::Input);
        ed::PinPivotAlignment(ImVec2(0.0f, 0.5f));
        ed::PinPivotSize(ImVec2(0.0f, 0.0f));

        DrawPinIcon(false, connected, IM_COL32(110, 195, 255, 255));
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::TextUnformatted(inpName.c_str());
        ed::EndPin();

        if (cls && ImGui::IsItemHovered())
        {
            for (const auto &fgdInp : cls->inputs)
            {
                if (fgdInp.name == inpName)
                {
                    ed::Suspend();
                    ImGui::BeginTooltip();
                    ImGui::Text("%s (%s)", fgdInp.name.c_str(), fgdInp.type.c_str());
                    if (!fgdInp.description.empty())
                        ImGui::TextWrapped("%s", fgdInp.description.c_str());
                    ImGui::EndTooltip();
                    ed::Resume();
                    break;
                }
            }
        }
    }
    if (!m_bShowUnusedPins && cls && !cls->inputs.empty())
    {
        if (ImGui::SmallButton("+ In"))
        {
            ed::Suspend();
            ImGui::OpenPopup("AddInputPinPopup");
            ed::Resume();
        }
    }
    ImGui::EndGroup();

    ImGui::SameLine(0.0f, 24.0f);

    ImGui::BeginGroup();
    float maxOutWidth = 0.0f;
    for (const auto &outName : outputPins)
    {
        float w = ImGui::CalcTextSize(outName.c_str()).x;
        if (w > maxOutWidth)
            maxOutWidth = w;
    }

    for (uint16_t i = 0; i < static_cast<uint16_t>(outputPins.size()); ++i)
    {
        const std::string &outName = outputPins[i];
        bool connected = false;
        for (const auto &link : mLinks)
        {
            if (link.fromNodeIndex == nodeIndex && link.eventName == outName)
            {
                connected = true;
                break;
            }
        }

        float textW = ImGui::CalcTextSize(outName.c_str()).x;
        if (maxOutWidth > textW)
        {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (maxOutWidth - textW));
        }

        ed::PinId pinId = MakeOutputPinId(node.uid, i);
        ed::BeginPin(pinId, ed::PinKind::Output);
        ed::PinPivotAlignment(ImVec2(1.0f, 0.5f));
        ed::PinPivotSize(ImVec2(0.0f, 0.0f));

        ImGui::TextUnformatted(outName.c_str());
        ImGui::SameLine(0.0f, 4.0f);
        DrawPinIcon(true, connected, IM_COL32(255, 175, 85, 255));
        ed::EndPin();

        if (cls && ImGui::IsItemHovered())
        {
            for (const auto &fgdOut : cls->outputs)
            {
                if (fgdOut.name == outName)
                {
                    ed::Suspend();
                    ImGui::BeginTooltip();
                    ImGui::Text("%s (%s)", fgdOut.name.c_str(), fgdOut.type.c_str());
                    if (!fgdOut.description.empty())
                        ImGui::TextWrapped("%s", fgdOut.description.c_str());
                    ImGui::EndTooltip();
                    ed::Resume();
                    break;
                }
            }
        }
    }
    if (!m_bShowUnusedPins && cls && !cls->outputs.empty())
    {
        if (ImGui::SmallButton("+ Out"))
        {
            ed::Suspend();
            ImGui::OpenPopup("AddOutputPinPopup");
            ed::Resume();
        }
    }
    ImGui::EndGroup();

    // Suspended FGD Pin Pickers
    ed::Suspend();
    if (ImGui::BeginPopup("AddInputPinPopup"))
    {
        if (cls)
        {
            for (const auto &inp : cls->inputs)
            {
                if (ImGui::MenuItem(inp.name.c_str()))
                {
                    if (std::find(node.extraInPins.begin(), node.extraInPins.end(), inp.name) == node.extraInPins.end())
                    {
                        node.extraInPins.push_back(inp.name);
                    }
                }
            }
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("AddOutputPinPopup"))
    {
        if (cls)
        {
            for (const auto &out : cls->outputs)
            {
                if (ImGui::MenuItem(out.name.c_str()))
                {
                    if (std::find(node.extraOutPins.begin(), node.extraOutPins.end(), out.name) == node.extraOutPins.end())
                    {
                        node.extraOutPins.push_back(out.name);
                    }
                }
            }
        }
        ImGui::EndPopup();
    }
    ed::Resume();

    ImGui::PopID();
    ed::EndNode();

    ImVec2 pos = ed::GetNodePosition(nodeId);
    node.x = pos.x;
    node.y = pos.y;
}

int LogicGraphEditor::FindNodeByUid(uint32_t uid) const
{
    for (size_t i = 0; i != mNodes.size(); ++i)
    {
        if (mNodes[i].uid == uid)
            return static_cast<int>(i);
    }
    return -1;
}

int LogicGraphEditor::FindLinkByUid(uint32_t uid) const
{
    for (size_t i = 0; i != mLinks.size(); ++i)
    {
        if (mLinks[i].uid == uid)
            return static_cast<int>(i);
    }
    return -1;
}

int LogicGraphEditor::FindNodeByEntityIndex(int entityIndex) const
{
    if (entityIndex < 0 || static_cast<size_t>(entityIndex) >= g_entities.size())
        return -1;
    const auto &ent = g_entities[entityIndex];
    auto it = ent.m_properties.find("targetname");
    if (it != ent.m_properties.end() && !it->second.empty())
    {
        int idx = FindNodeByTargetname(it->second);
        if (idx >= 0)
            return idx;
    }
    for (size_t i = 0; i != mNodes.size(); ++i)
    {
        if (mNodes[i].entityId == ent.m_id)
            return static_cast<int>(i);
    }
    return -1;
}

int LogicGraphEditor::FindNodeByTargetname(const std::string &tname) const
{
    if (tname.empty())
        return -1;
    for (size_t i = 0; i != mNodes.size(); ++i)
    {
        if (mNodes[i].targetname == tname)
            return static_cast<int>(i);
    }
    return -1;
}

void LogicGraphEditor::RemoveLinkAt(int linkIndex)
{
    if (linkIndex < 0 || static_cast<size_t>(linkIndex) >= mLinks.size())
        return;
    if (m_selectedLink == linkIndex)
        m_selectedLink = -1;
    else if (m_selectedLink > linkIndex)
        m_selectedLink--;
    mLinks.erase(mLinks.begin() + linkIndex);
}

void LogicGraphEditor::RemoveNodeAt(int nodeIndex)
{
    if (nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= mNodes.size())
        return;

    for (int i = static_cast<int>(mLinks.size()) - 1; i >= 0; --i)
    {
        if (mLinks[i].fromNodeIndex == nodeIndex || mLinks[i].toNodeIndex == nodeIndex)
        {
            RemoveLinkAt(i);
        }
        else
        {
            if (mLinks[i].fromNodeIndex > nodeIndex)
                mLinks[i].fromNodeIndex--;
            if (mLinks[i].toNodeIndex > nodeIndex)
                mLinks[i].toNodeIndex--;
        }
    }
    mNodes.erase(mNodes.begin() + nodeIndex);
}

void LogicGraphEditor::HandleCreationAndDeletion(const std::vector<FrameNodeCache> &cache)
{
    if (ed::BeginCreate(ImColor(255, 210, 100), 2.5f))
    {
        ed::PinId startPinId, endPinId;
        if (ed::QueryNewLink(&startPinId, &endPinId))
        {
            if (startPinId && endPinId)
            {
                bool startIsOut = false, endIsOut = false;
                uint32_t startNodeUid = 0, endNodeUid = 0;
                uint16_t startSlot = 0, endSlot = 0;

                bool okA = DecodePinId(startPinId, startIsOut, startNodeUid, startSlot);
                bool okB = DecodePinId(endPinId, endIsOut, endNodeUid, endSlot);

                if (okA && okB && !startIsOut && endIsOut)
                {
                    std::swap(startPinId, endPinId);
                    std::swap(startIsOut, endIsOut);
                    std::swap(startNodeUid, endNodeUid);
                    std::swap(startSlot, endSlot);
                }

                if (!okA || !okB || startIsOut == endIsOut)
                {
                    ed::RejectNewItem(ImColor(255, 70, 70), 2.0f);
                }
                else
                {
                    int fromIdx = FindNodeByUid(startNodeUid);
                    int toIdx = FindNodeByUid(endNodeUid);
                    if (fromIdx < 0 || toIdx < 0 ||
                        static_cast<size_t>(fromIdx) >= cache.size() ||
                        static_cast<size_t>(toIdx) >= cache.size())
                    {
                        ed::RejectNewItem(ImColor(255, 70, 70), 2.0f);
                    }
                    else if (ed::AcceptNewItem(ImColor(110, 235, 130), 3.0f))
                    {
                        const auto &outPins = cache[fromIdx].outPins;
                        const auto &inPins = cache[toIdx].inPins;

                        LogicLinkData newLink;
                        newLink.uid = m_nextUid++;
                        newLink.fromNodeIndex = fromIdx;
                        newLink.toNodeIndex = toIdx;
                        newLink.eventName = (static_cast<size_t>(startSlot) < outPins.size()) ? outPins[startSlot] : "OnTrigger";
                        newLink.inputName = (static_cast<size_t>(endSlot) < inPins.size()) ? inPins[endSlot] : "Trigger";
                        newLink.param = "";
                        newLink.delay = 0.0f;

                        mLinks.push_back(std::move(newLink));
                        m_selectedLink = static_cast<int>(mLinks.size()) - 1;
                    }
                }
            }
        }
    }
    ed::EndCreate();

    if (ed::BeginDelete())
    {
        ed::LinkId deletedLinkId;
        while (ed::QueryDeletedLink(&deletedLinkId))
        {
            if (ed::AcceptDeletedItem())
            {
                int idx = FindLinkByUid(DecodeLinkUid(deletedLinkId));
                if (idx >= 0)
                    RemoveLinkAt(idx);
            }
        }

        ed::NodeId deletedNodeId;
        while (ed::QueryDeletedNode(&deletedNodeId))
        {
            if (ed::AcceptDeletedItem())
            {
                int idx = FindNodeByUid(DecodeNodeUid(deletedNodeId));
                if (idx >= 0)
                    RemoveNodeAt(idx);
            }
        }
    }
    ed::EndDelete();

    ed::Suspend();

    ed::NodeId ctxNodeId;
    if (ed::ShowNodeContextMenu(&ctxNodeId))
    {
        m_contextNodeIndex = FindNodeByUid(DecodeNodeUid(ctxNodeId));
        ImGui::OpenPopup("NodeContextMenu");
    }

    ed::LinkId ctxLinkId;
    if (ed::ShowLinkContextMenu(&ctxLinkId))
    {
        m_contextLinkIndex = FindLinkByUid(DecodeLinkUid(ctxLinkId));
        ImGui::OpenPopup("LinkContextMenu");
    }

    if (ed::ShowBackgroundContextMenu())
    {
        ImGui::OpenPopup("BackgroundContextMenu");
    }

    if (ImGui::BeginPopup("NodeContextMenu"))
    {
        if (m_contextNodeIndex >= 0 && static_cast<size_t>(m_contextNodeIndex) < mNodes.size())
        {
            const auto &node = mNodes[m_contextNodeIndex];
            ImGui::TextDisabled("%s", !node.targetname.empty() ? node.targetname.c_str() : node.name.c_str());
            ImGui::Separator();

            if (ImGui::MenuItem("Select Entity in Viewport"))
            {
                for (size_t i = 0; i != g_entities.size(); ++i)
                {
                    auto it = g_entities[i].m_properties.find("targetname");
                    bool matchName = (!node.targetname.empty() && it != g_entities[i].m_properties.end() && it->second == node.targetname);
                    bool matchId = (node.entityId != 0 && g_entities[i].m_id == node.entityId);
                    if (matchName || matchId)
                    {
                        SelectSingleEntity(static_cast<int>(i));
                        break;
                    }
                }
            }

            if (ImGui::MenuItem("Remove Node from Graph"))
            {
                RemoveNodeAt(m_contextNodeIndex);
                m_contextNodeIndex = -1;
            }
        }
        ImGui::EndPopup();
    }

    if (ImGui::BeginPopup("LinkContextMenu"))
    {
        if (m_contextLinkIndex >= 0 && static_cast<size_t>(m_contextLinkIndex) < mLinks.size())
        {
            if (ImGui::MenuItem("Edit Link Parameters"))
            {
                m_selectedLink = m_contextLinkIndex;
            }
            if (ImGui::MenuItem("Delete Link"))
            {
                RemoveLinkAt(m_contextLinkIndex);
                m_contextLinkIndex = -1;
            }
        }
        ImGui::EndPopup();
    }

    if (ImGui::BeginPopup("BackgroundContextMenu"))
    {
        if (ImGui::MenuItem("Frame All Nodes (F)"))
        {
            m_requestNavigateAll = true;
        }
        if (g_iSelectedEntity >= 0 && static_cast<size_t>(g_iSelectedEntity) < g_entities.size())
        {
            const auto &selEnt = g_entities[g_iSelectedEntity];
            std::string label = "Add Selected Entity (" + selEnt.m_szName + ")";
            if (ImGui::MenuItem(label.c_str()))
            {
                AddEntityNode(g_iSelectedEntity);
            }
        }
        ImGui::EndPopup();
    }

    ed::Resume();
}

void LogicGraphEditor::DrawLinkInspector()
{
    int selCount = ed::GetSelectedObjectCount();
    if (selCount > 0)
    {
        std::vector<ed::LinkId> selLinks(selCount);
        int numLinks = ed::GetSelectedLinks(selLinks.data(), selCount);
        if (numLinks > 0)
        {
            int idx = FindLinkByUid(DecodeLinkUid(selLinks[0]));
            if (idx >= 0)
                m_selectedLink = idx;
        }
    }

    if (m_selectedLink < 0 || static_cast<size_t>(m_selectedLink) >= mLinks.size())
        return;

    LogicLinkData &link = mLinks[m_selectedLink];
    if (link.fromNodeIndex < 0 || static_cast<size_t>(link.fromNodeIndex) >= mNodes.size() ||
        link.toNodeIndex < 0 || static_cast<size_t>(link.toNodeIndex) >= mNodes.size())
    {
        m_selectedLink = -1;
        return;
    }

    ImGui::Separator();
    const auto &srcNode = mNodes[link.fromNodeIndex];
    const auto &dstNode = mNodes[link.toNodeIndex];
    const char *srcLabel = !srcNode.targetname.empty() ? srcNode.targetname.c_str() : srcNode.name.c_str();
    const char *dstLabel = !dstNode.targetname.empty() ? dstNode.targetname.c_str() : dstNode.name.c_str();

    ImGui::Text("Link: %s [%s]  -->  %s [%s]", srcLabel, link.eventName.c_str(), dstLabel, link.inputName.c_str());

    char paramBuf[256];
    std::snprintf(paramBuf, sizeof(paramBuf), "%s", link.param.c_str());
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::InputText("Parameter", paramBuf, sizeof(paramBuf)))
    {
        link.param = paramBuf;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100.0f);
    if (ImGui::DragFloat("Delay (s)", &link.delay, 0.05f, 0.0f, 3600.0f, "%.2f"))
    {
        if (link.delay < 0.0f)
            link.delay = 0.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete Wire"))
    {
        RemoveLinkAt(m_selectedLink);
    }
}

void LogicGraphEditor::AutoLayout()
{
    if (mNodes.empty())
        return;
    const int N = static_cast<int>(mNodes.size());

    std::vector<FrameNodeCache> cache;
    BuildFrameCache(cache);

    std::vector<std::vector<int>> undir(N), adj(N), pred(N);
    std::vector<bool> connected(N, false);
    for (const auto &l : mLinks)
    {
        if (l.fromNodeIndex < 0 || l.fromNodeIndex >= N)
            continue;
        if (l.toNodeIndex < 0 || l.toNodeIndex >= N)
            continue;
        if (l.fromNodeIndex == l.toNodeIndex)
            continue;
        undir[l.fromNodeIndex].push_back(l.toNodeIndex);
        undir[l.toNodeIndex].push_back(l.fromNodeIndex);
        adj[l.fromNodeIndex].push_back(l.toNodeIndex);
        pred[l.toNodeIndex].push_back(l.fromNodeIndex);
        connected[l.fromNodeIndex] = true;
        connected[l.toNodeIndex] = true;
    }

    std::vector<int> compId(N, -1);
    std::vector<std::vector<int>> comps;
    for (int i = 0; i < N; ++i)
    {
        if (compId[i] != -1)
            continue;
        if (!connected[i])
        {
            compId[i] = -2;
            continue;
        }
        std::vector<int> comp;
        std::vector<int> stack = {i};
        compId[i] = static_cast<int>(comps.size());
        while (!stack.empty())
        {
            int u = stack.back();
            stack.pop_back();
            comp.push_back(u);
            for (int v : undir[u])
            {
                if (compId[v] == -1)
                {
                    compId[v] = static_cast<int>(comps.size());
                    stack.push_back(v);
                }
            }
        }
        comps.push_back(std::move(comp));
    }

    auto estimateWidth = [&](int nodeIndex) -> float
    {
        const auto &node = mNodes[nodeIndex];
        int maxPinLen = 8;
        for (const auto &s : cache[nodeIndex].inPins)
            maxPinLen = std::max(maxPinLen, static_cast<int>(s.size()));
        for (const auto &s : cache[nodeIndex].outPins)
            maxPinLen = std::max(maxPinLen, static_cast<int>(s.size()));
        float pinColsW = 140.0f + maxPinLen * 7.0f;
        float titleW = static_cast<float>(node.targetname.size()) * 7.5f + 40.0f;
        return std::max({190.0f, pinColsW, titleW});
    };
    auto estimateHeight = [&](int nodeIndex) -> float
    {
        int rows = std::max(static_cast<int>(cache[nodeIndex].inPins.size()),
                            static_cast<int>(cache[nodeIndex].outPins.size()));
        return 68.0f + 22.0f * std::max(1, rows);
    };

    struct Placement
    {
        int idx;
        float rx, ry;
    };
    struct CompBox
    {
        float width = 0, height = 0;
        std::vector<Placement> placements;
    };
    std::vector<CompBox> boxes;

    const float kNodeGapX = 70.0f;
    const float kNodeGapY = 26.0f;
    const float kMaxColH = 1400.0f;

    for (const auto &comp : comps)
    {
        std::unordered_map<int, int> localIndeg;
        for (int u : comp)
            localIndeg[u] = 0;
        for (int u : comp)
            for (int v : adj[u])
                if (localIndeg.count(v))
                    localIndeg[v]++;

        std::vector<int> q;
        for (int u : comp)
            if (localIndeg[u] == 0)
                q.push_back(u);
        std::vector<int> topo;
        topo.reserve(comp.size());
        for (size_t qi = 0; qi < q.size(); ++qi)
        {
            int u = q[qi];
            topo.push_back(u);
            for (int v : adj[u])
                if (localIndeg.count(v) && --localIndeg[v] == 0)
                    q.push_back(v);
        }
        std::vector<bool> inTopo(N, false);
        for (int u : topo)
            inTopo[u] = true;
        for (int u : comp)
            if (!inTopo[u])
                topo.push_back(u);

        std::unordered_map<int, int> layer;
        for (int u : comp)
            layer[u] = 0;
        for (int u : topo)
            for (int v : adj[u])
                if (layer.count(v))
                    layer[v] = std::max(layer[v], layer[u] + 1);

        int maxL = 0;
        for (int u : comp)
            maxL = std::max(maxL, layer[u]);
        std::vector<std::vector<int>> byL(maxL + 1);
        for (int u : comp)
            byL[layer[u]].push_back(u);

        CompBox box;
        float xCur = 0.0f;
        std::unordered_map<int, float> placedY;

        for (int L = 0; L <= maxL; ++L)
        {
            if (L > 0)
            {
                std::unordered_map<int, float> bary;
                for (int u : byL[L])
                {
                    float sumY = 0.0f;
                    int cnt = 0;
                    for (int p : pred[u])
                    {
                        auto it = placedY.find(p);
                        if (it != placedY.end())
                        {
                            sumY += it->second;
                            cnt++;
                        }
                    }
                    bary[u] = (cnt > 0) ? (sumY / static_cast<float>(cnt)) : 1e9f;
                }
                std::stable_sort(byL[L].begin(), byL[L].end(), [&](int a, int b)
                                 { return bary[a] < bary[b]; });
            }

            float colW = 0.0f;
            for (int u : byL[L])
                colW = std::max(colW, estimateWidth(u));

            float yCur = 0.0f;
            float subX = xCur;
            for (int u : byL[L])
            {
                float h = estimateHeight(u);
                if (yCur > 0.0f && yCur + h > kMaxColH)
                {
                    subX += colW + kNodeGapX * 0.5f;
                    yCur = 0.0f;
                }
                box.placements.push_back({u, subX, yCur});
                placedY[u] = yCur + h * 0.5f;
                yCur += h + kNodeGapY;
                box.height = std::max(box.height, yCur);
            }
            float layerWidth = subX + colW - xCur;
            xCur += layerWidth + kNodeGapX;
        }
        box.width = xCur;
        boxes.push_back(std::move(box));
    }

    const float kCompPadX = 60.0f;
    const float kCompPadY = 80.0f;
    const float kOriginX = 80.0f;
    const float kOriginY = 80.0f;

    float totalArea = 0.0f;
    for (const auto &b : boxes)
        totalArea += (b.width + kCompPadX) * (b.height + kCompPadY);
    float targetWidth = std::max(std::sqrt(std::max(totalArea, 1.0f) * 2.2f), 1400.0f);

    float curX = kOriginX, curY = kOriginY, rowMaxH = 0.0f;
    for (auto &b : boxes)
    {
        if (curX > kOriginX && curX + b.width > kOriginX + targetWidth)
        {
            curX = kOriginX;
            curY += rowMaxH + kCompPadY;
            rowMaxH = 0.0f;
        }
        for (auto &p : b.placements)
        {
            mNodes[p.idx].x = curX + p.rx;
            mNodes[p.idx].y = curY + p.ry;
            mNodes[p.idx].posDirty = true;
        }
        curX += b.width + kCompPadX;
        rowMaxH = std::max(rowMaxH, b.height);
    }

    int isolatedCount = 0;
    for (int i = 0; i < N; ++i)
        if (!connected[i])
            isolatedCount++;
    if (isolatedCount > 0)
    {
        float isoBaseY = curY + rowMaxH + 400.0f;
        int isoCols = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(isolatedCount) * 1.5))));
        float isoCellW = 260.0f;
        float isoCellH = 140.0f;
        int k = 0;
        for (int i = 0; i < N; ++i)
        {
            if (connected[i])
                continue;
            int col = k % isoCols;
            int row = k / isoCols;
            mNodes[i].x = kOriginX + col * isoCellW;
            mNodes[i].y = isoBaseY + row * isoCellH;
            mNodes[i].posDirty = true;
            ++k;
        }
    }
}

void LogicGraphEditor::DrawPanel() {
    EnsureContext();

    bool hasValidSelection = (g_iSelectedEntity >= 0) &&
                             (g_entities.size() > static_cast< size_t >(g_iSelectedEntity));

    uint64_t currentSelId = 0;
    if (hasValidSelection) {
        currentSelId = g_entities[g_iSelectedEntity].m_id;
    }
    if (m_scopeMode != GraphScopeMode::FullMap && currentSelId != m_lastScopedEntityId) {
        m_lastScopedEntityId = currentSelId;
        if (currentSelId != 0) m_requestNavigateAll = true;
    }

    const char* scopeLabels[3] = { "Selected (1-Hop)", "Selected (2-Hop)", "Full Map" };
    int scopeIdx = static_cast< int >(m_scopeMode);
    ImGui::SetNextItemWidth(145.0f);
    if (ImGui::Combo("##GraphScope", &scopeIdx, scopeLabels, 3)) {
        m_scopeMode = static_cast< GraphScopeMode >(scopeIdx);
        m_requestNavigateAll = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Frame")) {
        m_requestNavigateAll = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Auto Layout")) {
        AutoLayout();
        m_requestNavigateAll = true;
    }
    ImGui::SameLine();
    if (hasValidSelection) {
        if (ImGui::Button("+ Add Selected")) {
            AddEntityNode(g_iSelectedEntity);
        }
        ImGui::SameLine();
    }
    ImGui::Checkbox("Show Unused Pins", &m_bShowUnusedPins);
    if (m_scopeMode == GraphScopeMode::FullMap) {
        ImGui::SameLine();
        ImGui::Checkbox("Hide Unconnected", &m_bHideUnconnected);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("| Nodes: %zu  Links: %zu", mNodes.size(), mLinks.size());

    if (m_scopeMode != GraphScopeMode::FullMap &&
        (!hasValidSelection || FindNodeByEntityIndex(g_iSelectedEntity) == -1)) {
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.35f, 1.0f),
            "Select an entity in the Scene/3D viewport (or click '+ Add Selected') to view its local I/O neighborhood.");
    }

    bool hasValidSelectedLink = (m_selectedLink >= 0) &&
                                (mLinks.size() > static_cast< size_t >(m_selectedLink));
    float footerHeight = hasValidSelectedLink ? 62.0f : 0.0f;

    std::vector< FrameNodeCache > cache;
    BuildFrameCache(cache);
    std::vector< bool > isVisible = ComputeVisibleNodeMask();

    ed::SetCurrentEditor(m_context);
    ed::Begin("EntityLogicGraph", ImVec2(0.0f, -footerHeight));

    for (size_t i = 0; i != mNodes.size(); ++i) {
        if (!isVisible[i]) continue;
        DrawNode(static_cast< int >(i), cache[i]);
    }

    for (size_t i = 0; i != mLinks.size(); ++i) {
        LogicLinkData& link = mLinks[i];
        if (link.uid == 0) link.uid = m_nextUid++;

        if (link.fromNodeIndex < 0 || static_cast< size_t >(link.fromNodeIndex) >= mNodes.size() ||
            link.toNodeIndex   < 0 || static_cast< size_t >(link.toNodeIndex)   >= mNodes.size()) {
            continue;
        }
        if (!isVisible[link.fromNodeIndex] || !isVisible[link.toNodeIndex]) {
            continue;
        }

        const auto& srcNode = mNodes[link.fromNodeIndex];
        const auto& dstNode = mNodes[link.toNodeIndex];
        const auto& outPins = cache[link.fromNodeIndex].outPins;
        const auto& inPins  = cache[link.toNodeIndex].inPins;

        uint16_t outSlot = 0;
        for (uint16_t s = 0; static_cast< size_t >(s) != outPins.size(); ++s) {
            if (outPins[s] == link.eventName) { outSlot = s; break; }
        }

        uint16_t inSlot = 0;
        for (uint16_t s = 0; static_cast< size_t >(s) != inPins.size(); ++s) {
            if (inPins[s] == link.inputName) { inSlot = s; break; }
        }

        ed::LinkId linkId = MakeLinkId(link.uid);
        ed::PinId outPin  = MakeOutputPinId(srcNode.uid, outSlot);
        ed::PinId inPin   = MakeInputPinId(dstNode.uid, inSlot);

        bool isSelected = (static_cast< int >(i) == m_selectedLink);
        ImVec4 wireColor = isSelected
            ? ImVec4(1.0f, 0.85f, 0.25f, 1.0f)
            : (link.delay > 0.0f ? ImVec4(0.45f, 0.85f, 1.0f, 0.95f) : ImVec4(0.85f, 0.88f, 0.92f, 0.90f));

        ed::Link(linkId, outPin, inPin, wireColor, isSelected ? 3.0f : 2.0f);

        if (!link.param.empty() || link.delay > 0.0f) {
            if (ed::GetHoveredLink() == linkId) {
                ed::Suspend();
                ImGui::BeginTooltip();
                ImGui::Text("%s -> %s", link.eventName.c_str(), link.inputName.c_str());
                if (!link.param.empty()) ImGui::Text("Param: %s", link.param.c_str());
                if (link.delay > 0.0f)   ImGui::Text("Delay: %.2fs", link.delay);
                ImGui::EndTooltip();
                ed::Resume();
            }
        }
    }

    HandleCreationAndDeletion(cache);

    if (m_requestNavigateAll || (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_F))) {
        ed::NavigateToContent(0.25f);
        m_requestNavigateAll = false;
    }

    ed::End();
    DrawLinkInspector();
    ed::SetCurrentEditor(nullptr);
}

void LogicGraphEditor::SaveToJson(nlohmann::json &outJson) const
{
    nlohmann::json nodesArr = nlohmann::json::array();
    for (const auto &n : mNodes)
    {
        nlohmann::json jn;
        jn["targetname"] = n.targetname;
        jn["entityId"] = n.entityId;
        jn["classname"] = n.classname;
        jn["name"] = n.name;
        jn["x"] = n.x;
        jn["y"] = n.y;
        jn["nodeType"] = n.nodeType;
        nodesArr.push_back(std::move(jn));
    }

    nlohmann::json linksArr = nlohmann::json::array();
    for (const auto &l : mLinks)
    {
        if (l.fromNodeIndex < 0 || static_cast<size_t>(l.fromNodeIndex) >= mNodes.size() ||
            l.toNodeIndex < 0 || static_cast<size_t>(l.toNodeIndex) >= mNodes.size())
        {
            continue;
        }
        nlohmann::json jl;
        jl["fromNodeIndex"] = l.fromNodeIndex;
        jl["toNodeIndex"] = l.toNodeIndex;
        jl["fromTarget"] = mNodes[l.fromNodeIndex].targetname;
        jl["toTarget"] = mNodes[l.toNodeIndex].targetname;
        jl["eventName"] = l.eventName;
        jl["inputName"] = l.inputName;
        jl["param"] = l.param;
        jl["delay"] = l.delay;
        linksArr.push_back(std::move(jl));
    }

    outJson["nodes"] = std::move(nodesArr);
    outJson["links"] = std::move(linksArr);
}

void LogicGraphEditor::LoadFromJson(const nlohmann::json &inJson)
{
    mNodes.clear();
    mLinks.clear();
    m_selectedLink = -1;
    m_contextNodeIndex = -1;
    m_contextLinkIndex = -1;
    m_nextUid = 1;

    DestroyContext();

    if (inJson.contains("nodes") && inJson["nodes"].is_array())
    {
        for (const auto &jn : inJson["nodes"])
        {
            LogicNodeData n;
            n.uid = m_nextUid++;
            n.targetname = jn.value("targetname", "");
            n.entityId = jn.value("entityId", static_cast<uint64_t>(0));
            n.classname = jn.value("classname", "");
            n.name = jn.value("name", "");
            n.x = jn.value("x", 0.0f);
            n.y = jn.value("y", 0.0f);
            n.posDirty = true;
            n.nodeType = jn.value("nodeType", static_cast<uint8_t>(0));

            if (n.classname.empty())
            {
                const CEntity *ent = nullptr;
                ResolveNodeClass(n, &ent);
                if (ent)
                    n.classname = ent->m_szName;
            }
            mNodes.push_back(std::move(n));
        }
    }

    if (inJson.contains("links") && inJson["links"].is_array())
    {
        for (const auto &jl : inJson["links"])
        {
            LogicLinkData l;
            l.uid = m_nextUid++;
            l.fromNodeIndex = jl.value("fromNodeIndex", -1);
            l.toNodeIndex = jl.value("toNodeIndex", -1);

            if ((l.fromNodeIndex < 0 || static_cast<size_t>(l.fromNodeIndex) >= mNodes.size()) && jl.contains("fromTarget"))
            {
                l.fromNodeIndex = FindNodeByTargetname(jl.value("fromTarget", ""));
            }
            if ((l.toNodeIndex < 0 || static_cast<size_t>(l.toNodeIndex) >= mNodes.size()) && jl.contains("toTarget"))
            {
                l.toNodeIndex = FindNodeByTargetname(jl.value("toTarget", ""));
            }

            if (l.fromNodeIndex < 0 || static_cast<size_t>(l.fromNodeIndex) >= mNodes.size() ||
                l.toNodeIndex < 0 || static_cast<size_t>(l.toNodeIndex) >= mNodes.size())
            {
                continue;
            }

            l.eventName = jl.value("eventName", "OnTrigger");
            l.inputName = jl.value("inputName", "Open");
            l.param = jl.value("param", "");
            l.delay = jl.value("delay", 0.0f);
            mLinks.push_back(std::move(l));
        }
    }

    m_requestNavigateAll = !mNodes.empty();
}

int LogicGraphEditor::EnsureEntityNode(int entityIndex) {
    if (entityIndex == -1 || !(g_entities.size() > static_cast< size_t >(entityIndex))) return -1;

    int existing = FindNodeByEntityIndex(entityIndex);
    if (existing >= 0) return existing;

    CEntity& ent = g_entities[entityIndex];
    std::string tname;
    auto it = ent.m_properties.find("targetname");
    if (it != ent.m_properties.end()) tname = it->second;

    if (tname.empty()) {
        int suffix = 1;
        while (true) {
            std::string candidate = ent.m_szName + "_" + std::to_string(suffix++);
            if (FindNodeByTargetname(candidate) == -1) {
                tname = candidate;
                ent.m_properties["targetname"] = tname;
                break;
            }
        }
    }

    LogicNodeData node;
    node.uid        = m_nextUid++;
    node.targetname = tname;
    node.entityId   = ent.m_id;
    node.classname  = ent.m_szName;
    node.name       = tname + " (" + ent.m_szName + ")";
    node.x          = 80.0f + static_cast< float >(mNodes.size() % 5) * 260.0f;
    node.y          = 80.0f + static_cast< float >(mNodes.size() / 5) * 200.0f;
    node.posDirty   = true;
    node.nodeType   = 0;
    mNodes.push_back(std::move(node));
    return static_cast< int >(mNodes.size()) - 1;
}


void LogicGraphEditor::AddEntityNode(int entityIndex) {
    int idx = EnsureEntityNode(entityIndex);
    if (idx < 0) return;
    m_bHideUnconnected = false;
    m_requestNavigateAll = true;
}

void DrawGraphEditorPanel() {
    if (!ImGui::Begin("Graph")) {
        ImGui::End();
        return;
    }
    g_logicGraph.DrawPanel();
    ImGui::End();
}
