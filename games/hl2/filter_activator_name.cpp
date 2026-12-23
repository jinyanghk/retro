// games/hl2/filter_activator_name.cpp
#include "filter_activator_name.h"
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

void filter_activator_name::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_filterName = data.GetString("filtername", "");
    m_negated = data.GetInt("Negated", data.GetInt("negated", 0)) != 0;
}

bool filter_activator_name::PassesFilter(Entity* activator) const {
    bool match = false;
    if (activator && !m_filterName.empty()) {
        const std::string& tn = activator->GetTargetname();
        if (m_filterName.back() == '*') {
            std::string prefix = m_filterName.substr(0, m_filterName.size() - 1);
            match = tn.size() >= prefix.size() && IEquals(tn.substr(0, prefix.size()), prefix);
        } else {
            match = IEquals(tn, m_filterName);
        }
    }
    return m_negated ? !match : match;
}
