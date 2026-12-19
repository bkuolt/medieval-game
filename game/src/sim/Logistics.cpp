/**
 * @file Logistics.cpp
 * @brief Implementation of villager transport FSM and local ambient animal behavior.
 */
#include "sim/Logistics.hpp"
#include <algorithm>
#include <cmath>

namespace medieval::sim {

namespace {

BuildingEntity* FindBuilding(std::vector<BuildingEntity>& buildings, uint32_t id) noexcept {
    for (auto& b : buildings) {
        if (b.id == id) {
            return &b;
        }
    }
    return nullptr;
}

bool MoveAlongPath(VillagerEntity& v, float simDt, const NavGrid& navGrid, const TerrainWorld& terrain) {
    if (v.pathIndex >= v.path.size()) {
        return true;
    }
    const glm::vec2 targetXZ{NavGrid::GridToWorldCenter(v.path[v.pathIndex])};
    const glm::vec2 posXZ{v.position.x, v.position.z};
    const glm::vec2 diff{targetXZ - posXZ};
    const float dist{glm::length(diff)};

    const glm::ivec2 curGrid{NavGrid::WorldToGrid(v.position.x, v.position.z)};
    const float speed{v.speedMps * navGrid.SpeedMultiplier(curGrid.x, curGrid.y)};
    const float step{speed * simDt};

    if (dist <= std::max(0.08f, step)) {
        v.position.x = targetXZ.x;
        v.position.z = targetXZ.y;
        v.position.y = terrain.HeightAt(v.position.x, v.position.z);
        ++v.pathIndex;
        return v.pathIndex >= v.path.size();
    }

    const glm::vec2 dir{diff / dist};
    v.position.x += dir.x * step;
    v.position.z += dir.y * step;
    v.position.y = terrain.HeightAt(v.position.x, v.position.z);
    v.yawRad = std::atan2(dir.x, dir.y);
    return false;
}

bool TryAssignJob(VillagerEntity& v, std::vector<BuildingEntity>& buildings,
                  const std::unordered_map<std::string, BuildingDef>& defs, const NavGrid& navGrid) {
    struct Candidate {
        uint32_t senderId;
        uint32_t receiverId;
        ItemKind item;
        int priority;
        float distSq;
    };

    std::optional<Candidate> best{};
    const glm::ivec2 vGrid{NavGrid::WorldToGrid(v.position.x, v.position.z)};

    for (const auto& receiver : buildings) {
        if (receiver.paused && receiver.phase == BuildingPhase::Active) {
            continue;
        }
        const auto defIt{defs.find(receiver.typeId)};
        if (defIt == defs.end()) {
            continue;
        }
        const BuildingDef& rDef{defIt->second};

        const bool isBuildSite{receiver.phase == BuildingPhase::Constructing};
        if (!isBuildSite && !rDef.recipe.hasRecipe) {
            continue;
        }
        const auto& neededArr{isBuildSite ? rDef.buildCost : rDef.recipe.inputs};
        const int prio{isBuildSite ? 3 : 1};

        for (size_t itemIdx{0}; itemIdx < kItemCount; ++itemIdx) {
            const uint32_t req{neededArr[itemIdx]};
            if (req == 0) {
                continue;
            }
            const uint32_t targetCap{isBuildSite ? req : req * 2};
            if (receiver.inputs[itemIdx] + receiver.reservedInputs[itemIdx] >= targetCap) {
                continue;
            }

            // Find closest sender with available unreserved output
            for (const auto& sender : buildings) {
                if (sender.id == receiver.id || sender.phase != BuildingPhase::Active) {
                    continue;
                }
                if (sender.outputs[itemIdx] <= sender.reservedOutputs[itemIdx]) {
                    continue;
                }
                const glm::vec2 d{glm::vec2{sender.entryCell - vGrid}};
                const float distSq{glm::dot(d, d)};
                if (!best || prio > best->priority || (prio == best->priority && distSq < best->distSq)) {
                    best = Candidate{sender.id, receiver.id, static_cast<ItemKind>(itemIdx), prio, distSq};
                }
            }
        }
    }

    if (!best) {
        return false;
    }

    auto* sender{FindBuilding(buildings, best->senderId)};
    auto* receiver{FindBuilding(buildings, best->receiverId)};
    if (!sender || !receiver) {
        return false;
    }

    auto pathToPickup{navGrid.FindPath(vGrid, sender->entryCell)};
    if (!pathToPickup) {
        return false;
    }

    const size_t idx{static_cast<size_t>(best->item)};
    sender->reservedOutputs[idx] += 1;
    receiver->reservedInputs[idx] += 1;

    v.sourceBuildingId = sender->id;
    v.targetBuildingId = receiver->id;
    v.item = best->item;
    v.isBuildDelivery = (receiver->phase == BuildingPhase::Constructing);
    v.carryPropId = std::string{CarryPropForItem(best->item)};
    v.path = std::move(*pathToPickup);
    v.pathIndex = 0;
    v.carryingVisual = false;
    v.state = VillagerState::WalkToPickup;
    return true;
}

} // namespace

void Logistics::Step(float simDt, std::vector<VillagerEntity>& villagers, std::vector<AnimalEntity>& animals,
                     std::vector<BuildingEntity>& buildings, const std::unordered_map<std::string, BuildingDef>& defs,
                     const NavGrid& navGrid, const TerrainWorld& terrain, float timeOfDay) {
    const bool eveningHours{timeOfDay >= 19.0f || timeOfDay < 5.5f};

    for (auto& v : villagers) {
        switch (v.state) {
        case VillagerState::Idle: {
            if (!v.path.empty()) {
                v.workingAtSlot = false;
                if (MoveAlongPath(v, simDt, navGrid, terrain)) {
                    v.path.clear();
                    v.pathIndex = 0;
                    v.waitTimer = 3.2f;
                }
                break;
            }
            v.waitTimer -= simDt;
            if (v.waitTimer <= 0.0f) {
                v.workingAtSlot = false;
                v.waitTimer = 0.6f;
                if (!TryAssignJob(v, buildings, defs, navGrid)) {
                    // Evening routine: stroll toward tavern or nearest active cottage
                    if (eveningHours && !buildings.empty()) {
                        const glm::ivec2 curGrid{NavGrid::WorldToGrid(v.position.x, v.position.z)};
                        const BuildingEntity* hangSpot{nullptr};
                        for (const auto& b : buildings) {
                            if (b.phase != BuildingPhase::Active)
                                continue;
                            if (b.typeId == "tavern" || b.typeId == "cottage_tile" || b.typeId == "cottage_thatch") {
                                if (!hangSpot || ((v.id + b.id) % 3 == 0)) {
                                    hangSpot = &b;
                                }
                            }
                        }
                        if (hangSpot) {
                            const glm::vec2 d{glm::vec2{hangSpot->entryCell - curGrid}};
                            if (glm::dot(d, d) > 9.0f) {
                                if (auto p{navGrid.FindPath(curGrid, hangSpot->entryCell)}; p) {
                                    v.path = std::move(*p);
                                    v.pathIndex = 0;
                                    break;
                                }
                            }
                        }
                    }
                    // Daytime artisan outdoor work animation if standing near an active workshop
                    if (!eveningHours) {
                        const glm::vec2 pXZ{v.position.x, v.position.z};
                        for (const auto& b : buildings) {
                            if (b.phase != BuildingPhase::Active || b.paused)
                                continue;
                            if (b.typeId == "stonemason" || b.typeId == "blacksmith" || b.typeId == "bakery" ||
                                b.typeId == "woodcutter_shed" || b.typeId == "wheat_field") {
                                const glm::vec3 bc{b.worldAabb.Center()};
                                const float dist2{glm::dot(pXZ - glm::vec2{bc.x, bc.z}, pXZ - glm::vec2{bc.x, bc.z})};
                                if (dist2 < 52.0f) {
                                    v.workingAtSlot = true;
                                    v.waitTimer = 2.4f;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            break;
        }
        case VillagerState::WalkToPickup: {
            auto* sender{FindBuilding(buildings, v.sourceBuildingId)};
            auto* receiver{FindBuilding(buildings, v.targetBuildingId)};
            if (!sender || !receiver) {
                ReleaseReservationsForBuilding(v.sourceBuildingId, villagers, buildings);
                v.state = VillagerState::Idle;
                v.carryingVisual = false;
                break;
            }
            if (MoveAlongPath(v, simDt, navGrid, terrain)) {
                v.state = VillagerState::PickUp;
                v.waitTimer = 0.35f;
            }
            break;
        }
        case VillagerState::PickUp: {
            v.waitTimer -= simDt;
            if (v.waitTimer <= 0.0f) {
                auto* sender{FindBuilding(buildings, v.sourceBuildingId)};
                auto* receiver{FindBuilding(buildings, v.targetBuildingId)};
                const size_t idx{static_cast<size_t>(v.item)};
                if (!sender || !receiver || sender->outputs[idx] == 0) {
                    if (sender && sender->reservedOutputs[idx] > 0)
                        sender->reservedOutputs[idx] -= 1;
                    if (receiver && receiver->reservedInputs[idx] > 0)
                        receiver->reservedInputs[idx] -= 1;
                    v.state = VillagerState::Idle;
                    v.carryingVisual = false;
                    break;
                }
                sender->outputs[idx] -= 1;
                if (sender->reservedOutputs[idx] > 0) {
                    sender->reservedOutputs[idx] -= 1;
                }

                const glm::ivec2 curGrid{NavGrid::WorldToGrid(v.position.x, v.position.z)};
                if (auto pathToDrop{navGrid.FindPath(curGrid, receiver->entryCell)}; pathToDrop) {
                    v.path = std::move(*pathToDrop);
                    v.pathIndex = 0;
                    v.carryingVisual = true;
                    v.state = VillagerState::WalkToDropoff;
                } else {
                    sender->outputs[idx] += 1;
                    if (receiver->reservedInputs[idx] > 0)
                        receiver->reservedInputs[idx] -= 1;
                    v.state = VillagerState::Idle;
                    v.carryingVisual = false;
                }
            }
            break;
        }
        case VillagerState::WalkToDropoff: {
            auto* receiver{FindBuilding(buildings, v.targetBuildingId)};
            if (!receiver) {
                v.state = VillagerState::Idle;
                v.carryingVisual = false;
                break;
            }
            if (MoveAlongPath(v, simDt, navGrid, terrain)) {
                v.state = VillagerState::DropOff;
            }
            break;
        }
        case VillagerState::DropOff: {
            auto* receiver{FindBuilding(buildings, v.targetBuildingId)};
            const size_t idx{static_cast<size_t>(v.item)};
            if (receiver) {
                receiver->inputs[idx] += 1;
                if (receiver->reservedInputs[idx] > 0) {
                    receiver->reservedInputs[idx] -= 1;
                }
            }
            v.carryingVisual = false;
            v.path.clear();
            v.pathIndex = 0;
            v.sourceBuildingId = 0;
            v.targetBuildingId = 0;
            v.state = VillagerState::Idle;
            v.waitTimer = 0.25f;
            break;
        }
        }
    }

    // Ambient animals (local wandering without A*)
    for (auto& a : animals) {
        if (!a.moving) {
            a.waitTimer -= simDt;
            if (a.waitTimer <= 0.0f) {
                const float angle{static_cast<float>((a.id * 73 + int(a.position.x * 13)) % 360) * 0.0174533f};
                const float rad{(a.kind == AnimalKind::Chicken) ? 2.8f : 4.8f};
                a.targetPos = a.anchorPos + glm::vec3{std::cos(angle) * rad, 0.0f, std::sin(angle) * rad};
                a.targetPos.y = terrain.HeightAt(a.targetPos.x, a.targetPos.z);
                a.moving = true;
            }
        } else {
            const glm::vec2 d{a.targetPos.x - a.position.x, a.targetPos.z - a.position.z};
            const float dist{glm::length(d)};
            const float speed{(a.kind == AnimalKind::Chicken) ? 1.1f
                              : (a.kind == AnimalKind::Pig)   ? 0.85f
                                                              : 0.75f};
            if (dist <= speed * simDt + 0.05f) {
                a.position = a.targetPos;
                a.moving = false;
                a.waitTimer = (a.kind == AnimalKind::Chicken) ? 2.2f : 3.6f;
            } else {
                const glm::vec2 dir{d / dist};
                a.position.x += dir.x * speed * simDt;
                a.position.z += dir.y * speed * simDt;
                a.position.y = terrain.HeightAt(a.position.x, a.position.z);
                a.yawRad = std::atan2(dir.x, dir.y);
            }
        }
    }
}

void Logistics::ReleaseReservationsForBuilding(uint32_t buildingId, std::vector<VillagerEntity>& villagers,
                                               std::vector<BuildingEntity>& buildings) {
    for (auto& v : villagers) {
        if (v.sourceBuildingId != buildingId && v.targetBuildingId != buildingId) {
            continue;
        }
        const size_t idx{static_cast<size_t>(v.item)};
        if (v.state == VillagerState::WalkToPickup || v.state == VillagerState::PickUp) {
            if (auto* s{FindBuilding(buildings, v.sourceBuildingId)}; s && s->reservedOutputs[idx] > 0) {
                s->reservedOutputs[idx] -= 1;
            }
        }
        if (v.state != VillagerState::Idle && v.state != VillagerState::DropOff) {
            if (auto* r{FindBuilding(buildings, v.targetBuildingId)}; r && r->reservedInputs[idx] > 0) {
                r->reservedInputs[idx] -= 1;
            }
        }
        v.state = VillagerState::Idle;
        v.carryingVisual = false;
        v.path.clear();
        v.pathIndex = 0;
        v.sourceBuildingId = 0;
        v.targetBuildingId = 0;
        v.waitTimer = 0.25f;
    }
}

} // namespace medieval::sim
