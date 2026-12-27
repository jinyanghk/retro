// engine/MapLoader.cpp
#include "IMapLoader.h"
#include "IFileSystem.h"
#include "RetroAPI.h"
#include <cstring>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

class MapLoaderImpl : public IMapLoader {
public:
    void SetFileSystem(IFileSystem* fs) override {
        m_fs = fs;
    }

    bool LoadMapBVH(const char* filename, MapData& outData) override {
        std::string resolvedPath = filename ? filename : "";
        if (m_fs && !resolvedPath.empty()) {
            const char* root = m_fs->GetGameRoot();
            if (root && root[0] != '\0') {
                std::string rootStr(root);
                if (resolvedPath.find(rootStr) != 0) {
                    if (rootStr.back() != '/' && rootStr.back() != '\\') {
                        rootStr += '/';
                    }
                    resolvedPath = rootStr + resolvedPath;
                }
            }
        }

        std::ifstream f(resolvedPath, std::ios::binary);
        if (!f.is_open()) {
            printf("[MapLoader] Cannot open %s\n", resolvedPath.c_str());
            return false;
        }

        char magic[4];
        f.read(magic, 4);
        if (strncmp(magic, "RBVH", 4) != 0) {   // 👈 改 "MBVH" → "RBVH"
            printf("[MapLoader] Invalid map format (expected RBVH)\n");
            return false;
        }

        uint32_t version = 0, lumpCount = 0;
        f.read((char*)&version, 4);
        f.read((char*)&lumpCount, 4);

        if (version < 3) {
            printf("[MapLoader] Map version %u < 3, please recompile map.bvh\n", version);
            return false;
        }

        std::vector<LumpDir> dirs(lumpCount);
        f.read((char*)dirs.data(), lumpCount * sizeof(LumpDir));

        auto FindLump = [&](uint32_t type) -> const LumpDir* {
            for (auto& d : dirs) if (d.type == type) return &d;
            return nullptr;
        };

        // 1) GEOMETRY (stride 11)
        if (auto d = FindLump(LUMP_GEOMETRY)) {
            f.seekg(d->offset);
            f.read((char*)&outData.nv, 4);
            f.read((char*)&outData.ni, 4);
            outData.verts.resize(outData.nv * 11);
            outData.indices.resize(outData.ni);
            f.read((char*)outData.verts.data(), outData.nv * 11 * 4);
            f.read((char*)outData.indices.data(), outData.ni * 4);
        }

        // 2) COLLISION
        if (auto d = FindLump(LUMP_COLLISION)) {
            f.seekg(d->offset);
            f.read((char*)&outData.cnv, 4);
            f.read((char*)&outData.cni, 4);
            outData.collisionVerts.resize(outData.cnv * 3);
            outData.collisionIndices.resize(outData.cni);
            f.read((char*)outData.collisionVerts.data(), outData.cnv * 3 * 4);
            f.read((char*)outData.collisionIndices.data(), outData.cni * 4);
        } else {
            outData.cnv = outData.nv;
            outData.cni = outData.ni;
            outData.collisionVerts.resize(outData.nv * 3);
            for (uint32_t i = 0; i < outData.nv; i++) {
                outData.collisionVerts[i * 3 + 0] = outData.verts[i * 11 + 0];
                outData.collisionVerts[i * 3 + 1] = outData.verts[i * 11 + 1];
                outData.collisionVerts[i * 3 + 2] = outData.verts[i * 11 + 2];
            }
            outData.collisionIndices = outData.indices;
        }

        // 3) ENTITIES
        if (auto d = FindLump(LUMP_ENTITIES)) {
            f.seekg(d->offset);
            uint32_t count = 0;
            f.read((char*)&count, 4);
            outData.entities.reserve(count);
            for (uint32_t i = 0; i < count; i++) {
                EntityRecord r{};
                f.read((char*)&r, sizeof(EntityRecord));
                std::string kvStr(r.kvJsonSize, '\0');
                if (r.kvJsonSize) f.read(&kvStr[0], r.kvJsonSize);

                MapData::EntityKV e;
                e.classname = LumpString(r.classname, 64);
                e.origin    = glm::vec3(r.origin[0], r.origin[1], r.origin[2]);
                e.angles    = glm::vec3(r.angles[0], r.angles[1], r.angles[2]);
                e.bboxMins  = glm::vec3(r.bboxMins[0], r.bboxMins[1], r.bboxMins[2]);
                e.bboxMaxs  = glm::vec3(r.bboxMaxs[0], r.bboxMaxs[1], r.bboxMaxs[2]);
                try {
                    e.kv = kvStr.empty() ? nlohmann::json::object() : nlohmann::json::parse(kvStr);
                } catch (const std::exception& ex) {
                    printf("Entity %s kv parse error: %s\n", e.classname.c_str(), ex.what());
                    e.kv = nlohmann::json::object();
                }
                outData.entities.push_back(std::move(e));
            }
        }

        // 4) MATERIALS
        if (auto d = FindLump(LUMP_MATERIALS)) {
            f.seekg(d->offset);
            uint32_t count = 0;
            f.read((char*)&count, 4);
            std::vector<MaterialGroupRecord> recs(count);
            f.read((char*)recs.data(), count * sizeof(MaterialGroupRecord));
            outData.materialGroups.reserve(count);
            for (auto& r : recs) {
                MapData::MaterialGroup g;
                g.name        = LumpString(r.name, 64);
                g.indexOffset = r.indexOffset;
                g.indexCount  = r.indexCount;
                outData.materialGroups.push_back(std::move(g));
            }
            printf("[MapLoader] Loaded %u material groups\n", count);
        }

        // 5) NAVGRID
        if (auto d = FindLump(LUMP_NAVGRID)) {
            f.seekg(d->offset);
            NavGridHeader hdr;
            f.read((char*)&hdr, sizeof(NavGridHeader));
            outData.navMinX = hdr.minX;
            outData.navMinZ = hdr.minZ;
            outData.navCellSize = hdr.cellSize;
            outData.navCols = hdr.cols;
            outData.navRows = hdr.rows;
            outData.navWalkable.resize(hdr.cols * hdr.rows);
            f.read((char*)outData.navWalkable.data(), hdr.cols * hdr.rows);
            outData.navHeights.resize(hdr.cols * hdr.rows);
            f.read((char*)outData.navHeights.data(), hdr.cols * hdr.rows * sizeof(float));
        }

        // 6) NODEGRAPH
        if (auto d = FindLump(LUMP_NODEGRAPH)) {
            f.seekg(d->offset);
            uint32_t nodeCount, linkCount;
            f.read((char*)&nodeCount, 4);
            f.read((char*)&linkCount, 4);

            std::vector<NodeRecord> nodeRecs(nodeCount);
            f.read((char*)nodeRecs.data(), nodeCount * sizeof(NodeRecord));

            std::vector<uint32_t> nodeLinks(linkCount);
            f.read((char*)nodeLinks.data(), linkCount * 4);

            outData.navNodes.resize(nodeCount);
            for (uint32_t i = 0; i < nodeCount; ++i) {
                outData.navNodes[i].pos = glm::vec3(nodeRecs[i].pos[0], nodeRecs[i].pos[1], nodeRecs[i].pos[2]);
                for (uint32_t l = 0; l < nodeRecs[i].numLinks; ++l) {
                    outData.navNodes[i].links.push_back(nodeLinks[nodeRecs[i].firstLink + l]);
                }
            }
            printf("[MapLoader] Loaded %u navigation nodes, %u links.\n", nodeCount, linkCount);
        }

        // 7) LUMP_LOGIC
        if (auto d = FindLump(LUMP_LOGIC)) {
            f.seekg(d->offset);
            uint32_t count = 0;
            f.read((char*)&count, 4);

            std::vector<LogicNodeRecord> recs(count);
            f.read((char*)recs.data(), count * sizeof(LogicNodeRecord));

            outData.logicNodes.reserve(count);
            for (const auto& r : recs) {
                MapData::LogicNode node;
                node.eventName   = LumpString(r.eventName, 64);
                node.sourceName  = LumpString(r.sourceName, 64);   // 👈 新增
                node.targetName  = LumpString(r.targetName, 64);
                node.inputName   = LumpString(r.inputName, 64);
                node.param       = LumpString(r.param, 128);
                node.delay       = r.delay;
                node.repeatCount = (int32_t)r.repeatCount;
                node.nodeType    = r.nodeType;                     // 👈 新增
                outData.logicNodes.push_back(std::move(node));
            }
            printf("[MapLoader] Loaded %u logic nodes.\n", count);
        }

        // 8) LUMP_STATIC_PROPS
        if (auto d = FindLump(LUMP_STATIC_PROPS)) {
            f.seekg(d->offset);
            uint32_t count = 0;
            f.read((char*)&count, 4);
            outData.staticProps.reserve(count);
            for (uint32_t i = 0; i < count; ++i) {
                StaticPropRecord r{};
                f.read((char*)&r, sizeof(StaticPropRecord));
                MapData::StaticProp sp;
                sp.origin = glm::vec3(r.origin[0], r.origin[1], r.origin[2]);
                sp.angles = glm::vec3(r.angles[0], r.angles[1], r.angles[2]);
                sp.model = LumpString(r.model, 128);
                outData.staticProps.push_back(std::move(sp));
            }
            printf("[MapLoader] Loaded %u static props.\n", count);
        }

        printf("Loaded map: Version=%u, Lumps=%u, Entities=%zu\n",
               version, lumpCount, outData.entities.size());
        return true;
    }

private:
    IFileSystem* m_fs = nullptr;
};

RETRO_EXTERN_C IMapLoader* CreateMapLoader() {
    return new MapLoaderImpl();
}

RETRO_EXTERN_C void DestroyMapLoader(IMapLoader* p) {
    delete p;
}
