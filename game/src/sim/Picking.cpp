/**
 * @file Picking.cpp
 * @brief Implementation of raymarching terrain intersection and building/villager AABB picking.
 */
#include "sim/Picking.hpp"
#include <algorithm>
#include <limits>

namespace medieval::sim {

bgl::core::Ray RayFromNdc(glm::vec2 ndc, const glm::mat4& invViewProj) noexcept {
    const glm::vec4 nearH{invViewProj * glm::vec4{ndc.x, ndc.y, 0.0f, 1.0f}};
    const glm::vec4 farH{invViewProj * glm::vec4{ndc.x, ndc.y, 1.0f, 1.0f}};
    const glm::vec3 nearP{glm::vec3{nearH} / nearH.w};
    const glm::vec3 farP{glm::vec3{farH} / farH.w};
    return bgl::core::Ray{nearP, glm::normalize(farP - nearP)};
}

std::optional<glm::vec3> IntersectRayTerrain(const bgl::core::Ray& ray, const TerrainWorld& terrain) noexcept {
    float prevT{0.5f};
    glm::vec3 prevP{ray.origin + ray.direction * prevT};
    if (prevP.y <= terrain.HeightAt(prevP.x, prevP.z)) {
        return glm::vec3{prevP.x, terrain.HeightAt(prevP.x, prevP.z), prevP.z};
    }

    for (float t{1.5f}; t <= 160.0f; t += 1.0f) {
        const glm::vec3 p{ray.origin + ray.direction * t};
        if (p.y <= terrain.HeightAt(p.x, p.z)) {
            float lo{prevT};
            float hi{t};
            for (int i{0}; i < 8; ++i) {
                const float mid{0.5f * (lo + hi)};
                const glm::vec3 mp{ray.origin + ray.direction * mid};
                if (mp.y <= terrain.HeightAt(mp.x, mp.z)) {
                    hi = mid;
                } else {
                    lo = mid;
                }
            }
            const glm::vec3 hit{ray.origin + ray.direction * (0.5f * (lo + hi))};
            return glm::vec3{hit.x, terrain.HeightAt(hit.x, hit.z), hit.z};
        }
        prevT = t;
    }
    return std::nullopt;
}

std::optional<uint32_t> IntersectRayBuilding(const bgl::core::Ray& ray,
                                             std::span<const BuildingEntity> buildings,
                                             float maxDist) noexcept {
    float bestT{maxDist};
    std::optional<uint32_t> bestId{};
    for (const auto& b : buildings) {
        float tMin{0.0f};
        float tMax{maxDist};
        if (b.worldAabb.Intersects(ray, tMin, tMax) && tMin > 0.0f && tMin < bestT) {
            bestT = tMin;
            bestId = b.id;
        }
    }
    return bestId;
}

std::optional<uint32_t> IntersectRayVillager(const bgl::core::Ray& ray,
                                             std::span<const VillagerEntity> villagers,
                                             float maxDist) noexcept {
    float bestT{maxDist};
    std::optional<uint32_t> bestId{};
    for (const auto& v : villagers) {
        const bgl::core::AABB box{
            .minBound = v.position + glm::vec3{-0.55f, 0.0f, -0.55f},
            .maxBound = v.position + glm::vec3{0.55f, 1.85f, 0.55f},
        };
        float tMin{0.0f};
        float tMax{maxDist};
        if (box.Intersects(ray, tMin, tMax) && tMin > 0.0f && tMin < bestT) {
            bestT = tMin;
            bestId = v.id;
        }
    }
    return bestId;
}

} // namespace medieval::sim
