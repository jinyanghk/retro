// npc_template_maker.cpp
#include "npc_template_maker.h"
#include "World.h"

void npc_template_maker::Spawn(World& world, const EntitySpawnData& data) {
    npc_maker::Spawn(world, data);
    m_templateName = data.GetString("TemplateName", data.GetString("templatename", ""));
}

void npc_template_maker::DoSpawnNPC(World& world, Entity* activator) {
    if (m_templateName.empty()) {
        npc_maker::DoSpawnNPC(world, activator);
        return;
    }

    auto templates = world.FindEntitiesByName(m_templateName);
    for (Entity* tmpl : templates) {
        if (tmpl && !tmpl->IsPendingKill()) {
            tmpl->AcceptInput(world, "ForceSpawn", activator ? activator : this, "");
        }
    }

    m_totalSpawned++;
    FireOutput(world, "OnSpawnNPC", activator);
    if (m_maxNPCCount >= 0 && m_totalSpawned >= m_maxNPCCount && !m_allSpawnedFired) {
        m_allSpawnedFired = true;
        FireOutput(world, "OnAllSpawned", activator);
    }
}
