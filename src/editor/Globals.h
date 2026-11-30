// src/editor/SceneGlobals.h
#pragma once

#include <glm/glm.hpp>

#include <vector>
#include <set>

#include "imgui.h"      // ★ 必须加这一行
#include "Brush.h"
#include "Entity.h"
#include "ImGuizmo.h"

enum GizmoMode {
    GIZMO_NONE = 0,
    GIZMO_TRANSLATE,
    GIZMO_ROTATE,
    GIZMO_SCALE,
    GIZMO_FACE,
    GIZMO_EDGE,
    GIZMO_VERTEX
};

extern GizmoMode g_iGizmoMode;

enum SubEditMode {
    SUB_NONE = 0,
    SUB_FACE,
    SUB_EDGE,
    SUB_VERTEX
};

extern int   g_iSubEditMode;      // SUB_NONE / SUB_FACE / SUB_EDGE / SUB_VERTEX
extern int   g_iSubEditIndex;     // 选中面/边/点的索引
extern bool  g_bSubDragging;

extern std::vector<CBrush>  g_brushes;
extern std::vector<CEntity> g_entities;

extern int   g_iSelectedBrush;
extern int   g_iSelectedEntity;
extern int   g_iSelectedFace;

// Gizmo 状态（由 ImGuizmo 驱动）
extern ImGuizmo::OPERATION g_CurrentGizmoOperation;
extern ImGuizmo::MODE      g_CurrentGizmoMode;
extern bool                g_bUseSnap;
extern float               g_Snap[3];
extern float               g_Bounds[6];
extern bool                g_bBoundSizing;
extern bool                g_bBoundSizingSnap;
extern float               g_BoundsSnap[3];

extern float g_flGridSize;

extern bool  g_bShowGizmo;
extern bool  g_bXRayGizmo;
extern bool  g_bAutoSaveEnabled;
extern bool  g_bBlockToolActive;

extern bool g_bShowNav;

extern bool g_bFlyMode;

extern bool g_bRenderTexture;

// 全局开关
extern bool g_bShowBrushes;
extern bool g_bShowEntities;
extern bool g_bShowGraph;

extern std::vector<BrushGroup> g_brushGroups;
extern std::vector<uint8_t> g_brushVisible;
extern std::vector<uint8_t> g_entityVisible;

extern std::vector<std::string> g_allMaterials;

extern int g_iSelectedGroup; // 👈 新增：当前选中的组

extern uint64_t g_nextUniqueId;
extern uint64_t GenerateUniqueID();
extern int FindGroupIndexById(uint64_t groupId);
extern bool IsGroupAncestor(uint64_t ancestorId, uint64_t childId);
extern int FindBrushGroupIndex(uint64_t bid);
extern int FindEntityGroupIndex(uint64_t eid);

// 👈 新增：工具模式
enum EditorTool {
    TOOL_SELECT = 0,
    TOOL_MULTI_SELECT,
    TOOL_CREATE_BRUSH,
    TOOL_CREATE_ENTITY,
};

extern EditorTool  g_iCurrentTool;
extern std::string g_szPendingEntityClass;  // Create Entity 当前选中的类名

// 新增多选 ID 集合
extern std::set<uint64_t> g_selectedBrushIds;
extern std::set<uint64_t> g_selectedEntityIds;

// 辅助函数
void ClearSelection();
void SelectSingleBrush(int index);
void SelectSingleEntity(int index);
void AddBrushToSelection(int index);
void AddEntityToSelection(int index);
void ToggleBrushSelection(int index);
void ToggleEntitySelection(int index);