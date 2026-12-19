/**
 * @file WorldLoader.hpp
 * @brief Platform-neutral JSON parser for items.json, buildings.json, and world_01.json.
 */
#ifndef MEDIEVAL_SIM_WORLDLOADER_HPP
#define MEDIEVAL_SIM_WORLDLOADER_HPP

#include "core/Types.hpp"
#include "sim/GameTypes.hpp"
#include <glm/glm.hpp>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace medieval::sim {

struct WorldBuildingSpawn {
    std::string typeId{};
    int gridX{0};
    int gridZ{0};
    float rotYDeg{0.0f};
};

struct WorldRoadSpawn {
    glm::ivec2 from{0, 0};
    glm::ivec2 to{0, 0};
    bool cobble{false};
};

struct WorldPropSpawn {
    std::string typeId{};
    float x{0.0f};
    float z{0.0f};
    float rotYDeg{0.0f};
};

struct WorldPointLightSpawn {
    glm::vec3 pos{0.0f};
    glm::vec3 color{1.0f};
    float radius{8.0f};
    float intensity{4.0f};
};

struct WorldInitData {
    std::string worldId{"world_01"};
    uint32_t seed{42019};
    float waterLevel{-0.8f};
    glm::vec3 initialCamTarget{0.0f};
    float initialCamYawDeg{38.0f};
    float initialCamDist{26.0f};
    float sunAzimuthDeg{42.0f};
    float sunElevationDeg{40.0f};
    std::array<uint32_t, kItemCount> startingResources{};
    std::vector<WorldBuildingSpawn> buildings{};
    std::vector<WorldRoadSpawn> roads{};
    std::vector<WorldPropSpawn> props{};
    std::vector<WorldPointLightSpawn> pointLights{};
};

class WorldLoader {
public:
    static bgl::core::Result<std::unordered_map<std::string, BuildingDef>>
    ParseBuildingsJson(std::string_view jsonText);

    static bgl::core::Result<WorldInitData> ParseWorldJson(std::string_view jsonText);
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_WORLDLOADER_HPP
