/**
 * @file Economy.cpp
 * @brief Implementation of 5-chain medieval production, construction sites, and happiness calculation.
 */
#include "sim/Economy.hpp"
#include <algorithm>
#include <cmath>

namespace medieval::sim {

namespace {

bool HasAllInputs(const std::array<uint32_t, kItemCount>& storage,
                  const std::array<uint32_t, kItemCount>& required) noexcept {
    for (size_t i{0}; i < kItemCount; ++i) {
        if (storage[i] < required[i]) {
            return false;
        }
    }
    return true;
}

bool HasOutputCapacity(const std::array<uint32_t, kItemCount>& storage,
                       const std::array<uint32_t, kItemCount>& produced, uint32_t maxPerGood) noexcept {
    for (size_t i{0}; i < kItemCount; ++i) {
        if (produced[i] > 0 && storage[i] + produced[i] > maxPerGood) {
            return false;
        }
    }
    return true;
}

} // namespace

void Economy::Step(float simDt, std::vector<BuildingEntity>& buildings,
                   const std::unordered_map<std::string, BuildingDef>& defs, ResourceCounts& globalResources,
                   float happiness01, bool hasToolsBonus, std::vector<uint32_t>& outCompletedBuildingIds,
                   std::vector<AudioEvent>& outAudio, std::vector<ProductionPopupEvent>& outPopups,
                   uint32_t& outBreadProducedTotal, uint32_t& outToolsProducedTotal) {
    const float speedMult{std::clamp(0.65f + happiness01 * 0.60f, 0.65f, 1.25f) * (hasToolsBonus ? 1.25f : 1.0f)};

    for (auto& b : buildings) {
        if (b.bounceTimer > 0.0f) {
            b.bounceTimer = std::max(0.0f, b.bounceTimer - simDt);
        }

        const auto defIt{defs.find(b.typeId)};
        if (defIt == defs.end()) {
            continue;
        }
        const BuildingDef& def{defIt->second};

        if (b.phase == BuildingPhase::Constructing) {
            if (HasAllInputs(b.inputs, def.buildCost)) {
                b.buildProgressSec += simDt * speedMult;
                if (b.buildProgressSec >= b.buildDurationSec) {
                    for (size_t i{0}; i < kItemCount; ++i) {
                        b.inputs[i] = 0;
                        b.reservedInputs[i] = 0;
                    }
                    b.phase = BuildingPhase::Active;
                    b.buildProgressSec = b.buildDurationSec;
                    b.bounceTimer = 0.35f;
                    outCompletedBuildingIds.push_back(b.id);
                    outAudio.push_back(AudioEvent{
                        .kind = AudioEvent::Kind::PlaySfx3D,
                        .soundId = "build_complete",
                        .worldPos = b.worldAabb.Center(),
                    });
                }
            }
            continue;
        }

        if (b.paused || !def.recipe.hasRecipe || b.durationSec <= 0.0f) {
            b.missingInputWarning = false;
            b.storageFullWarning = false;
            continue;
        }

        // If building requires workers, scale speed by assigned ratio (minimum 0.25 if at least 1 assigned)
        float workerScale{1.0f};
        if (b.workersRequired > 0) {
            if (b.workersAssigned == 0) {
                continue;
            }
            workerScale = static_cast<float>(b.workersAssigned) / static_cast<float>(b.workersRequired);
        }

        const bool inputsReady{HasAllInputs(b.inputs, def.recipe.inputs)};
        const bool outputsReady{HasOutputCapacity(b.outputs, def.recipe.outputs, kMaxPerGood)};
        b.missingInputWarning = !inputsReady;
        b.storageFullWarning = !outputsReady;

        if (!inputsReady || !outputsReady) {
            continue;
        }

        b.progressSec += simDt * speedMult * workerScale;
        while (b.progressSec >= b.durationSec) {
            b.progressSec -= b.durationSec;
            for (size_t i{0}; i < kItemCount; ++i) {
                b.inputs[i] -= def.recipe.inputs[i];
                b.outputs[i] += def.recipe.outputs[i];
                if (def.recipe.inputs[i] > 0 && globalResources.totals[i] >= def.recipe.inputs[i]) {
                    globalResources.totals[i] -= def.recipe.inputs[i];
                }
                globalResources.totals[i] += def.recipe.outputs[i];
                if (def.recipe.outputs[i] > 0) {
                    outPopups.push_back(ProductionPopupEvent{
                        .worldPos = b.worldAabb.Center() + glm::vec3{0.0f, 2.2f, 0.0f},
                        .item = static_cast<ItemKind>(i),
                        .amount = def.recipe.outputs[i],
                    });
                }
            }
            outBreadProducedTotal += def.recipe.outputs[static_cast<size_t>(ItemKind::Bread)];
            outToolsProducedTotal += def.recipe.outputs[static_cast<size_t>(ItemKind::Tools)];

            if (b.typeId == "bakery") {
                outAudio.push_back({AudioEvent::Kind::PlaySfx3D, "bakery_oven", b.worldAabb.Center(), 0.7f, false});
            } else if (b.typeId == "stonemason") {
                outAudio.push_back(
                    {AudioEvent::Kind::PlaySfx3D, "stonemason_hammer", b.worldAabb.Center(), 0.7f, false});
            } else if (b.typeId == "blacksmith") {
                outAudio.push_back(
                    {AudioEvent::Kind::PlaySfx3D, "blacksmith_anvil", b.worldAabb.Center(), 0.75f, false});
            }
        }
    }
}

uint32_t Economy::CountFoodVarieties(const ResourceCounts& resources) noexcept {
    uint32_t count{0};
    for (ItemKind k : {ItemKind::Bread, ItemKind::Apples, ItemKind::Vegetables, ItemKind::Cheese, ItemKind::Fish}) {
        if (resources.Get(k) > 0) {
            ++count;
        }
    }
    return count;
}

float Economy::ComputeHappiness(const std::vector<BuildingEntity>& buildings,
                                const std::unordered_map<std::string, BuildingDef>& defs,
                                const ResourceCounts& resources) noexcept {
    float foodScore{0.0f};
    if (resources.Get(ItemKind::Bread) > 0)
        foodScore += 0.25f;
    if (resources.Get(ItemKind::Apples) > 0)
        foodScore += 0.15f;
    const uint32_t varieties{CountFoodVarieties(resources)};
    foodScore += static_cast<float>(varieties) * 0.04f; // up to +20% for all 5 foods

    float auraBonus{0.0f};
    uint32_t housingCount{0};
    uint32_t connectedCount{0};

    for (const auto& b : buildings) {
        if (b.phase != BuildingPhase::Active) {
            continue;
        }
        const auto it{defs.find(b.typeId)};
        if (it == defs.end()) {
            continue;
        }
        if (it->second.populationBonus > 0) {
            ++housingCount;
            if (!b.missingRoadWarning) {
                ++connectedCount;
            }
        }
        if (it->second.happinessAura > 0.0f) {
            auraBonus += it->second.happinessAura;
        }
    }

    const float roadScore{(housingCount > 0) ? 0.20f * (static_cast<float>(connectedCount) / float(housingCount))
                                             : 0.20f};
    return std::clamp(0.15f + foodScore + std::min(0.40f, auraBonus) + roadScore, 0.25f, 1.0f);
}

} // namespace medieval::sim
