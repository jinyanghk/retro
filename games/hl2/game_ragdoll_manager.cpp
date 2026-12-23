// game_ragdoll_manager.cpp
#include "game_ragdoll_manager.h"
#include "World.h"
#include <cctype>
#include <cstdlib>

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

void game_ragdoll_manager::Spawn(World& world, const EntitySpawnData& data) {
    Entity::Spawn(world, data);
    m_maxRagdollCount = data.GetInt("MaxRagdollCount", data.GetInt("maxragdollcount", -1));
}

void game_ragdoll_manager::AcceptInput(World& world, const std::string& inputName,
                                       Entity* activator, const std::string& param) {
    if (IEquals(inputName, "SetMaxRagdollCount")) {
        m_maxRagdollCount = std::atoi(param.c_str());
        return;
    }
    Entity::AcceptInput(world, inputName, activator, param);
}
