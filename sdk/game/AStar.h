#pragma once

#include "MapData.h"
#include <glm/glm.hpp>
#include <vector>
#include "RetroAPI.h"

RETRO_API std::vector<glm::vec3> FindPath(const MapData& map, const glm::vec3& start, const glm::vec3& end);