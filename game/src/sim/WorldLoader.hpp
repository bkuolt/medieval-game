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

/** @brief Initial building placement entry parsed from `world_01.json`. */
struct WorldBuildingSpawn {
    std::string typeId{}; ///< Building definition key.
    int gridX{0};         ///< Grid center X coordinate.
    int gridZ{0};         ///< Grid center Z coordinate.
    float rotYDeg{0.0f};  ///< Rotation around Y axis in degrees.
};

/** @brief Initial road segment connecting two grid coordinates. */
struct WorldRoadSpawn {
    glm::ivec2 from{0, 0}; ///< Segment start grid cell.
    glm::ivec2 to{0, 0};   ///< Segment end grid cell.
    bool cobble{false};    ///< `true` for cobblestone, `false` for dirt road.
};

/** @brief Decorative prop placement entry parsed from `world_01.json`. */
struct WorldPropSpawn {
    std::string typeId{}; ///< Prop prefab identifier.
    float x{0.0f};        ///< World X coordinate (meters).
    float z{0.0f};        ///< World Z coordinate (meters).
    float rotYDeg{0.0f};  ///< Rotation around Y axis in degrees.
};

/** @brief Warm lantern or hearth point light spawn descriptor. */
struct WorldPointLightSpawn {
    glm::vec3 pos{0.0f};   ///< World-space position (meters).
    glm::vec3 color{1.0f}; ///< Linear RGB light color.
    float radius{8.0f};    ///< Attenuation radius (meters).
    float intensity{4.0f}; ///< Luminous intensity multiplier.
};

/** @brief Complete initial settlement configuration parsed from JSON. */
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

/**
 * @class WorldLoader
 * @brief Parses JSON building definitions and initial world layouts into strongly typed structs.
 */
class WorldLoader {
public:
    /** @brief Parses a map of building definitions indexed by `typeId`. */
    static bgl::core::Result<std::unordered_map<std::string, BuildingDef>>
    ParseBuildingsJson(std::string_view jsonText);

    /** @brief Parses an initial scenario layout (`world_01.json`). */
    static bgl::core::Result<WorldInitData> ParseWorldJson(std::string_view jsonText);
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_WORLDLOADER_HPP
