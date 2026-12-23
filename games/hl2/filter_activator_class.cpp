// games/hl2/filter_activator_class.cpp
#include "filter_activator_class.h"
#include "World.h"
#include <cctype>

namespace {
bool IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}
} // namespace

void filter_activator_class::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_filterClass = data.GetString("FilterClass", data.GetString("filterclass", ""));
    m_negated = data.GetInt("Negated", data.GetInt("negated", 0)) != 0;
}

bool filter_activator_class::PassesFilter(Entity* activator) const {
    bool match = activator && IEquals(activator->GetClassname(), m_filterClass);
    return m_negated ? !match : match;
}
