#include "MapCompiler.h"
#include <fstream>
#include <iostream>
#include <cstring>
#include <string>

static void AppendLumpRaw(std::vector<char>& outBuffer,
                          std::vector<LumpDir>& dirs,
                          uint32_t type, const std::vector<char>& raw)
{
    printf("[Packer] Appending lump type: %u, size: %zu\n", type, raw.size()); // 👈 加上这行！
    LumpDir d;
    d.type   = type;
    d.offset = (uint32_t)outBuffer.size();
    d.size   = (uint32_t)raw.size();
    outBuffer.insert(outBuffer.end(), raw.begin(), raw.end());
    while (outBuffer.size() % 4) outBuffer.push_back(0);
    dirs.push_back(d);
}

bool PackLumps(const MapData& map,
               const MeshBuffers& renderMesh,
               const MeshBuffers& collisionMesh,
               const NavGrid& navGrid,
               const std::vector<NodeRecord>& nodeRecs, 
               const std::vector<uint32_t>& nodeLinks,                
               const char* outPath)
{
    std::vector<char> outBuffer;
    std::vector<LumpDir> dirs;

    size_t headerStart = outBuffer.size();
    outBuffer.resize(12 + 12 * sizeof(LumpDir), 0); // v5

    // ---- LUMP_GEOMETRY (stride 9) ----
    {
        std::vector<char> buf;
        auto PushU32 = [&](uint32_t v){ buf.insert(buf.end(), (char*)&v, (char*)&v + 4); };
        uint32_t nv = (uint32_t)(renderMesh.verts.size() / 11);  //v7 11 stride
        uint32_t ni = (uint32_t)renderMesh.indices.size();
        PushU32(nv); PushU32(ni);
        buf.insert(buf.end(), (const char*)renderMesh.verts.data(),
                   (const char*)renderMesh.verts.data() + renderMesh.verts.size()*4);
        buf.insert(buf.end(), (const char*)renderMesh.indices.data(),
                   (const char*)renderMesh.indices.data() + renderMesh.indices.size()*4);
        AppendLumpRaw(outBuffer, dirs, LUMP_GEOMETRY, buf);
    }

    // ---- LUMP_MATERIALS (v6) ----
    {
        std::vector<char> buf;
        uint32_t groupCount = (uint32_t)renderMesh.materialGroups.size();
        buf.insert(buf.end(), (char*)&groupCount, (char*)&groupCount + 4);

        for (const auto& g : renderMesh.materialGroups) {
            MaterialGroupRecord rec{};
            strncpy(rec.name, g.name.c_str(), 63);
            rec.indexOffset = g.indexOffset;
            rec.indexCount  = g.indexCount;
            buf.insert(buf.end(), (char*)&rec, (char*)&rec + sizeof(MaterialGroupRecord));
        }
        AppendLumpRaw(outBuffer, dirs, LUMP_MATERIALS, buf);
    }

    // ---- LUMP_COLLISION ----
    {
        std::vector<char> buf;
        auto PushU32 = [&](uint32_t v){ buf.insert(buf.end(), (char*)&v, (char*)&v + 4); };
        uint32_t cnv = (uint32_t)(collisionMesh.verts.size() / 3);
        uint32_t cni = (uint32_t)collisionMesh.indices.size();
        PushU32(cnv); PushU32(cni);
        buf.insert(buf.end(), (const char*)collisionMesh.verts.data(),
                   (const char*)collisionMesh.verts.data() + collisionMesh.verts.size()*4);
        buf.insert(buf.end(), (const char*)collisionMesh.indices.data(),
                   (const char*)collisionMesh.indices.data() + collisionMesh.indices.size()*4);
        AppendLumpRaw(outBuffer, dirs, LUMP_COLLISION, buf);
    }

    // ---- LUMP_ENTITIES (v3) ----
    // 布局: u32 count, 然后 count 次 [EntityRecord + kvJson bytes]
    {
        std::vector<char> buf;
        uint32_t count = (uint32_t)map.entities.size();
        buf.insert(buf.end(), (char*)&count, (char*)&count + 4);

        for (const auto& e : map.entities) {
            EntityRecord r{};
            strncpy(r.classname, e.classname.c_str(), 63);

            r.origin[0]=e.origin.x;   r.origin[1]=e.origin.y;   r.origin[2]=e.origin.z;
            r.angles[0]=e.angles.x;   r.angles[1]=e.angles.y;   r.angles[2]=e.angles.z;
            r.bboxMins[0]=e.bboxMins.x; r.bboxMins[1]=e.bboxMins.y; r.bboxMins[2]=e.bboxMins.z;
            r.bboxMaxs[0]=e.bboxMaxs.x; r.bboxMaxs[1]=e.bboxMaxs.y; r.bboxMaxs[2]=e.bboxMaxs.z;

            // properties
            nlohmann::json kv = nlohmann::json::object();
            if (e.properties.is_object()) kv.update(e.properties);
            std::string s = kv.dump();
            r.kvJsonSize = (uint32_t)s.size();

            buf.insert(buf.end(), (char*)&r, (char*)&r + sizeof(EntityRecord));
            buf.insert(buf.end(), s.data(), s.data() + s.size());
        }
        AppendLumpRaw(outBuffer, dirs, LUMP_ENTITIES, buf);
    }

    // ---- LUMP_NAVGRID ----
    if (navGrid.cols > 0 && navGrid.rows > 0) {
        std::vector<char> buf;
        NavGridHeader hdr;
        hdr.minX = navGrid.minX;
        hdr.minZ = navGrid.minZ;
        hdr.cellSize = navGrid.cellSize;
        hdr.cols = navGrid.cols;
        hdr.rows = navGrid.rows;
        buf.insert(buf.end(), (char*)&hdr, (char*)&hdr + sizeof(NavGridHeader));
        buf.insert(buf.end(), navGrid.walkable.begin(), navGrid.walkable.end());
        // 👈 别忘了这行
        buf.insert(buf.end(), (char*)navGrid.heights.data(), (char*)navGrid.heights.data() + navGrid.heights.size() * 4);        
        AppendLumpRaw(outBuffer, dirs, LUMP_NAVGRID, buf);
    }

    // ---- LUMP_NODEGRAPH ----
    if (!nodeRecs.empty()) {
        std::vector<char> buf;
        uint32_t nodeCount = (uint32_t)nodeRecs.size();
        uint32_t linkCount = (uint32_t)nodeLinks.size();
        
        buf.insert(buf.end(), (char*)&nodeCount, (char*)&nodeCount + 4);
        buf.insert(buf.end(), (char*)&linkCount, (char*)&linkCount + 4);
        buf.insert(buf.end(), (char*)nodeRecs.data(), (char*)nodeRecs.data() + nodeRecs.size() * sizeof(NodeRecord));
        buf.insert(buf.end(), (char*)nodeLinks.data(), (char*)nodeLinks.data() + nodeLinks.size() * 4);
        
        AppendLumpRaw(outBuffer, dirs, LUMP_NODEGRAPH, buf);
    }  

    // ---- LUMP_LOGIC ----
    if (!map.logicNodes.empty()) {
        std::vector<char> buf;
        uint32_t count = (uint32_t)map.logicNodes.size();
        buf.insert(buf.end(), (char*)&count, (char*)&count + 4);

        for (const auto& node : map.logicNodes) {
            LogicNodeRecord rec{};
            strncpy(rec.eventName,  node.eventName,  63);
            strncpy(rec.sourceName, node.sourceName, 63);  // 👈 新增
            strncpy(rec.targetName, node.targetName, 63);
            strncpy(rec.inputName,  node.inputName,  63);
            strncpy(rec.param,      node.param,      127);
            rec.delay       = node.delay;
            rec.repeatCount = node.repeatCount;
            rec.nodeType    = node.nodeType;               // 👈 新增

            buf.insert(buf.end(), (char*)&rec, (char*)&rec + sizeof(LogicNodeRecord));
        }

        AppendLumpRaw(outBuffer, dirs, LUMP_LOGIC, buf);
    }

    // ---- LUMP_STATIC_PROPS ----
    if (!map.staticProps.empty()) {
        std::vector<char> buf;
        uint32_t count = (uint32_t)map.staticProps.size();
        buf.insert(buf.end(), (char*)&count, (char*)&count + 4);
        for (const auto& sp : map.staticProps) {
            StaticPropRecord r{};
            r.origin[0] = sp.origin.x;
            r.origin[1] = sp.origin.y;
            r.origin[2] = sp.origin.z;
            r.angles[0] = sp.angles.x;
            r.angles[1] = sp.angles.y;
            r.angles[2] = sp.angles.z;
            strncpy(r.model, sp.model.c_str(), 127);
            buf.insert(buf.end(), (char*)&r, (char*)&r + sizeof(StaticPropRecord));
        }
        AppendLumpRaw(outBuffer, dirs, LUMP_STATIC_PROPS, buf);
    }


    // ---- 回填头部 ----
    uint32_t lumpCount = (uint32_t)dirs.size();
    memcpy(&outBuffer[headerStart + 0], "RBVH", 4);   // 👈 改 "MBVH" → "RBVH"
    uint32_t version = MAP_VERSION;
    memcpy(&outBuffer[headerStart + 4], &version, 4);
    memcpy(&outBuffer[headerStart + 8], &lumpCount, 4);
    memcpy(&outBuffer[headerStart + 12], dirs.data(), lumpCount * sizeof(LumpDir));

    std::ofstream out(outPath, std::ios::binary);
    if (!out.is_open()) { std::cerr << "Cannot write " << outPath << "\n"; return false; }
    out.write(outBuffer.data(), outBuffer.size());
    out.close();

    printf("Compiled %s: Version=%u, Lumps=%u, Entities=%zu\n",
           outPath, version, lumpCount, map.entities.size());
    return true;
}