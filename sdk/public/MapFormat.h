#pragma once

#include <cstdint>
#include <cstring>
#include <string>

static constexpr uint32_t MAP_MAGIC   = 0x48564252; // "RBVH" (little-endian: 52 42 56 48)
static constexpr uint32_t MAP_VERSION = 13; // v13: add static props

enum LumpType : uint32_t {
    LUMP_GEOMETRY   = 1,
    LUMP_COLLISION  = 2,
    LUMP_ENTITIES   = 3,
    LUMP_MATERIALS  = 4,
    LUMP_NAVGRID    = 5,
    LUMP_NODEGRAPH  = 6, 
    LUMP_LOGIC      = 7,
    LUMP_STATIC_PROPS = 8,
};

#pragma pack(push, 1)
struct LumpDir {
    uint32_t type;
    uint32_t offset;
    uint32_t size;
};

struct TriggerRecord {
    float mins[3];
    float maxs[3];
    char  target[64];
};


struct EntityRecord {
    char     classname[64];
    float    origin[3];
    float    angles[3];
    float    bboxMins[3];
    float    bboxMaxs[3];
    uint32_t kvJsonSize;
    // 紧跟 kvJsonSize 字节 UTF-8
};

struct NavGridHeader {
    float minX, minZ;
    float cellSize;
    uint32_t cols, rows;
    // 紧跟 cols * rows 个 uint8_t
};

struct LogicNodeRecord {
    char eventName[64];
    char sourceName[64];   // 👈 新增：事件源实体 targetname
    char targetName[64];
    char inputName[64];
    char param[128];  // added by google AI
    float delay = 0.0f;
    uint32_t repeatCount = (uint32_t)-1;
    uint8_t nodeType = 0;  // 👈 新增：0=EntityEvent, 1=Condition, 2=Delay (预留)
    uint8_t _pad[3] = {};  // 对齐填充
};
static_assert(sizeof(LogicNodeRecord) == 396, "LogicNodeRecord size mismatch");

struct NodeRecord {
    float pos[3];
    uint32_t firstLink;
    uint32_t numLinks;
};

struct StaticPropRecord {
    float origin[3];   // 12
    float angles[3];   // 12
    char  model[128];  // 128
};                     // total 152
static_assert(sizeof(StaticPropRecord) == 152, "StaticPropRecord size mismatch");

// v6: 材质分组记录
// 布局: u32 groupCount, [MaterialGroupRecord] × groupCount
struct MaterialGroupRecord {
    char     name[64];       // 材质名
    uint32_t indexOffset;    // 在 LUMP_GEOMETRY.indices 里的起始下标
    uint32_t indexCount;     // 索引个数（6 的倍数）
};

#pragma pack(pop)

inline std::string LumpString(const char* arr, size_t maxLen) {
    size_t n = strnlen(arr, maxLen);
    return std::string(arr, n);
}