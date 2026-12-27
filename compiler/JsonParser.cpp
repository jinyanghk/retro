#include "MapCompiler.h"
#include <fstream>
#include <iostream>
#include <cmath>

using json = nlohmann::json;

static Vec3 GetVec3(const json& je, const char* key, Vec3 fallback) {
    if (!je.contains(key) || je[key].size() < 3) return fallback;
    return Vec3{ je[key][0].get<float>(), je[key][1].get<float>(), je[key][2].get<float>() };
}

bool ParseJson(const char* path, MapData& out) {
    std::ifstream f(path);
    if (!f.is_open()) { std::cerr << "Cannot open " << path << "\n"; return false; }
    json data;
    try { f >> data; } catch (const std::exception& e) {
        std::cerr << "json parse error: " << e.what() << "\n"; return false;
    }

    // ================= 1. 解析 Brushes =================
    if (data.contains("brushes")) {
        int brushCount = 0;
        for (const auto& jb : data["brushes"]) {
            Brush b;
            
            // 👈 优先解析真实的多边形面
            if (jb.contains("faces") && jb["faces"].is_array()) {
                for (const auto& jf : jb["faces"]) {
                    BrushFace face;
                    face.material = jf.value("material", "DEV/DEV_MEASUREGENERIC01");
                    face.uaxis    = jf.value("uaxis", "[1 0 0 0] 1");
                    face.vaxis    = jf.value("vaxis", "[0 1 0 0] 1");
                    
                    // 保存面法线
                    if (jf.contains("normal") && jf["normal"].size() >= 3) {
                        face.normal.x = jf["normal"][0].get<float>();
                        face.normal.y = jf["normal"][1].get<float>();
                        face.normal.z = jf["normal"][2].get<float>();
                    }

                    // 解析该面的顶点
                    if (jf.contains("vertices")) {
                        for (const auto& jv : jf["vertices"]) {
                            face.verts.push_back({ 
                                jv[0].get<float>(), 
                                jv[1].get<float>(), 
                                jv[2].get<float>() 
                            });
                        }
                    }
                    if (!face.verts.empty()) {
                        b.faces.push_back(face);
                    }
                }
            }

            // 原有的 AABB 兜底（如果没有 faces，或者编辑器生成的小方块）
            if (jb.contains("vertices") && jb["vertices"].size() >= 8) {
                for (const auto& jv : jb["vertices"])
                    b.verts.push_back({ jv[0].get<float>(), jv[1].get<float>(), jv[2].get<float>() });
            } else if (jb.contains("position") && jb.contains("halfSize")) {
                float px = jb["position"][0], py = jb["position"][1], pz = jb["position"][2];
                float hx = jb["halfSize"][0], hy = jb["halfSize"][1], hz = jb["halfSize"][2];

                b.verts = {
                    { px - hx, py - hy, pz - hz },
                    { px + hx, py - hy, pz - hz },
                    { px + hx, py + hy, pz - hz },
                    { px - hx, py + hy, pz - hz },
                    { px - hx, py - hy, pz + hz },
                    { px + hx, py - hy, pz + hz },
                    { px + hx, py + hy, pz + hz },
                    { px - hx, py + hy, pz + hz }
                };
            }

            // 处理包围盒（用于编辑器里的框选）
            if (jb.contains("position") && jb.contains("halfSize")) {
                float px = jb["position"][0], py = jb["position"][1], pz = jb["position"][2];
                float hx = jb["halfSize"][0], hy = jb["halfSize"][1], hz = jb["halfSize"][2];
                b.mins = { px - hx, py - hy, pz - hz };
                b.maxs = { px + hx, py + hy, pz + hz };
            } else if (!b.verts.empty()) {
                for (auto& v : b.verts) {
                    b.mins.x = std::min(b.mins.x, v.x); b.maxs.x = std::max(b.maxs.x, v.x);
                    b.mins.y = std::min(b.mins.y, v.y); b.maxs.y = std::max(b.maxs.y, v.y);
                    b.mins.z = std::min(b.mins.z, v.z); b.maxs.z = std::max(b.maxs.z, v.z);
                }
            }

            // 只要有顶点或者面，就收进刷子
            if (!b.verts.empty() || !b.faces.empty()) {
                out.brushes.push_back(std::move(b));
                brushCount++;
            }
        }
        printf("[JsonParser] Loaded %d brushes.\n", brushCount);
    }

    // ================= 2. 解析 Entities =================
    if (data.contains("entities")) {
        for (const auto& je : data["entities"]) {
            Entity e;
            e.classname = je.value("classname", "");
/*            
            // 👈 新增：拦截 worldspawn 抓取 skyname
            if (e.classname == "worldspawn") {
                if (je.contains("properties") && je["properties"].is_object()) {
                    const auto& props = je["properties"];
                    if (props.contains("skyname") && props["skyname"].is_string()) {
                        out.skyName = props["skyname"].get<std::string>();
                    }
                }
                continue; // 抓完就跳过，不把它当普通实体加入 out.entities
            }
*/
            e.origin    = GetVec3(je, "origin",    {0,0,0});
            e.angles    = GetVec3(je, "angles",    {0,0,0});
            e.bboxMins  = GetVec3(je, "bbox_mins", {-32,-32,-32});
            e.bboxMaxs  = GetVec3(je, "bbox_maxs", { 32, 32, 32});

            if (je.contains("properties") && je["properties"].is_object())
                e.properties = je["properties"];

            if (e.classname == "info_player_start") {
                out.spawnPos[0]    = e.origin.x;
                out.spawnPos[1]    = e.origin.y;
                out.spawnPos[2]    = e.origin.z;
                out.spawnAngles[0] = e.angles.x;
                out.spawnAngles[1] = e.angles.y;
                out.spawnAngles[2] = e.angles.z;
            }

            out.entities.push_back(std::move(e));
        }
    }

    // ================= 2.5 Static Props =================
    if (data.contains("static_props") && data["static_props"].is_array()) {
        for (const auto& jp : data["static_props"]) {
            MapData::StaticProp sp;
            sp.origin = Vec3{
                jp["origin"][0].get<float>(),
                jp["origin"][1].get<float>(),
                jp["origin"][2].get<float>()
            };
            if (jp.contains("angles") && jp["angles"].size() >= 3) {
                sp.angles = Vec3{
                    jp["angles"][0].get<float>(),
                    jp["angles"][1].get<float>(),
                    jp["angles"][2].get<float>()
                };
            }
            sp.model = jp.value("model", "");
            out.staticProps.push_back(std::move(sp));
        }
        printf("[JsonParser] Loaded %zu static props.\n", out.staticProps.size());
    }

    // ================= 3. 解析 Logic =================
    auto pushLogic = [&](const json& jl) {
        LogicNodeRecord node{};
        strncpy(node.eventName,  jl.value("event",  "").c_str(), 63);
        strncpy(node.sourceName, jl.value("source", "").c_str(), 63);
        strncpy(node.targetName, jl.value("target", "").c_str(), 63);
        strncpy(node.inputName,  jl.value("input",  "").c_str(), 63);
        strncpy(node.param,      jl.value("param",  "").c_str(), 127);
        node.delay       = jl.value("delay", 0.0f);
        node.repeatCount = (uint32_t)jl.value("repeat", -1);
        node.nodeType    = (uint8_t)jl.value("type", 0);
        out.logicNodes.push_back(node);
    };

    if (data.contains("logic")) {
        const auto& lj = data["logic"];
        if (lj.is_array()) {
            for (const auto& jl : lj) pushLogic(jl);
        } else if (lj.is_object() && lj.contains("links") && lj["links"].is_array()) {
            for (const auto& jl : lj["links"]) pushLogic(jl);
        }
        printf("[JsonParser] Loaded %zu logic nodes.\n", out.logicNodes.size());
    }

    return true;
}
