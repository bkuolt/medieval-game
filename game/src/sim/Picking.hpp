/**
 * @file Picking.hpp
 * @brief Platform-neutral ray-terrain, ray-building, and ray-villager intersection helpers.
 */
#ifndef MEDIEVAL_SIM_PICKING_HPP
#define MEDIEVAL_SIM_PICKING_HPP

#include "core/Types.hpp"
#include "sim/GameTypes.hpp"
#include "sim/TerrainWorld.hpp"
#include <glm/glm.hpp>
#include <optional>
#include <span>

namespace medieval::sim {

[[nodiscard]] bgl::core::Ray RayFromNdc(glm::vec2 ndc, const glm::mat4& invViewProj) noexcept;
[[nodiscard]] std::optional<glm::vec3> IntersectRayTerrain(const bgl::core::Ray& ray,
                                                           const TerrainWorld& terrain) noexcept;
[[nodiscard]] std::optional<uint32_t> IntersectRayBuilding(const bgl::core::Ray& ray,
                                                           std::span<const BuildingEntity> buildings,
                                                           float maxDist = 160.0f) noexcept;
[[nodiscard]] std::optional<uint32_t> IntersectRayVillager(const bgl::core::Ray& ray,
                                                           std::span<const VillagerEntity> villagers,
                                                           float maxDist = 160.0f) noexcept;

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_PICKING_HPP
