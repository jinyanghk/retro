// games/shared/prop_static.h
#pragma once
#include "Entity.h"

class prop_static : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;

    std::string GetRenderModel() const override {
        if (m_model.size() > 4 && m_model.substr(m_model.size() - 4) == ".mdl") {
            return m_model.substr(0, m_model.size() - 4) + ".gltf";
        }
        return m_model;
    }

    int GetRenderEntityType() const override { return 0; }

    void SetModel(const std::string& m) { m_model = m; }

    std::string m_model;
};