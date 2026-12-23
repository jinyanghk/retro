#pragma once

#include "Entity.h"
#include "MapData.h"
#include <string>
#include <vector>

class point_template : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

private:
    void CaptureTemplates(World& world);
    void ForceSpawn(World& world, Entity* activator);

    std::vector< std::string > m_templateNames;
    std::vector< MapData::EntityKV > m_templates;
    bool m_captured = false;
    bool m_preserveTemplates = false;
};
