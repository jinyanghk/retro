// npc_template_maker.h
#pragma once
#include "npc_maker.h"
#include <string>

class npc_template_maker : public npc_maker {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
protected:
    void DoSpawnNPC(World& world, Entity* activator) override;
private:
    std::string m_templateName;
};
