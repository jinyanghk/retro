#include "point_template.h"
#include "EntityFactory.h"
#include "World.h"
#include <cctype>
#include <cstdio>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast< unsigned char >(a[i])) !=
            std::tolower(static_cast< unsigned char >(b[i]))) {
            return false;
        }
    }
    return true;
}
} // namespace

void point_template::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);

    int spawnflags = data.GetInt("spawnflags", 0);
    m_preserveTemplates = (spawnflags & 1) != 0; // SF_POINTTEMPLATE_DONTREMOVETEMPLATE

    m_templateNames.clear();
    for (int i = 1; i <= 16; ++i) {
        char key[32];
        std::snprintf(key, sizeof(key), "Template%02d", i);
        std::string name = data.GetString(key, "");
        if (name.empty()) {
            std::snprintf(key, sizeof(key), "template%02d", i);
            name = data.GetString(key, "");
        }
        if (!name.empty()) {
            m_templateNames.push_back(name);
        }
    }

    // Capture immediately for entities already spawned before this point_template
    CaptureTemplates(world);
}

void point_template::CaptureTemplates(World& world) {
    if (m_captured) return;

    const MapData* mapData = world.GetMapData();
    if (!mapData) return;

    m_templates.clear();
    for (const std::string& tname : m_templateNames) {
        for (const auto& rec : mapData->entities) {
            std::string recTarget;
            if (rec.kv.is_object()) {
                if (rec.kv.contains("properties") && rec.kv["properties"].is_object() &&
                    rec.kv["properties"].contains("targetname") && rec.kv["properties"]["targetname"].is_string()) {
                    recTarget = rec.kv["properties"]["targetname"].get< std::string >();
                } else if (rec.kv.contains("targetname") && rec.kv["targetname"].is_string()) {
                    recTarget = rec.kv["targetname"].get< std::string >();
                }
            }
            if (!recTarget.empty() && IEquals(recTarget, tname)) {
                m_templates.push_back(rec);
            }
        }

        if (!m_preserveTemplates) {
            auto liveEnts = world.FindEntitiesByName(tname);
            for (Entity* e : liveEnts) {
                if (e && e != this) {
                    e->MarkForKill();
                }
            }
        }
    }

    m_captured = true;
}

void point_template::ForceSpawn(World& world, Entity* activator) {
    if (!m_captured) CaptureTemplates(world);

    for (const auto& rec : m_templates) {
        world.SpawnEntityFromRecord(rec);
    }
    FireOutput(world, "OnEntitySpawned", activator);
}

void point_template::AcceptInput(World& world, const std::string& inputName,
                                 Entity* activator, const std::string& param) {
    if (IEquals(inputName, "ForceSpawn")) {
        ForceSpawn(world, activator);
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
