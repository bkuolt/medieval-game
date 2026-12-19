/**
 * @file VillagerAnim.cpp
 * @brief Implementation of independent per-villager/animal skeletal animation and prop attachment.
 */
#include "render/VillagerAnim.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace medieval::render {

namespace {

std::string_view ClipForVillagerState(sim::VillagerState st, bool carrying) noexcept {
    switch (st) {
        case sim::VillagerState::WalkToPickup:
            return "Walk";
        case sim::VillagerState::WalkToDropoff:
            return carrying ? "WalkCarry" : "Walk";
        case sim::VillagerState::PickUp:
        case sim::VillagerState::DropOff:
            return "Work";
        default:
            return "Idle";
    }
}

std::string_view ClipForAnimal(const sim::AnimalEntity& a) noexcept {
    if (a.moving) {
        return "Walk";
    }
    if (a.waitTimer < 1.3f) {
        return (a.kind == sim::AnimalKind::Chicken) ? "Peck" : "Graze";
    }
    return "Idle";
}

} // namespace

void VillagerAnim::RegisterVillager(uint32_t entityId, std::string_view prefabId, InstantiatedPrefab prefab,
                                    PrefabRegistry& registry, bgl::scene::Scene& scene) {
    AnimatedActorVisual actor{};
    actor.sourcePrefabId = std::string{prefabId};
    actor.prefab = std::move(prefab);
    actor.animTime = static_cast<float>(entityId % 7) * 0.27f;

    actor.socketCarryNode = PrefabRegistry::FindNodeByName(actor.prefab.rootNode, "socket_carry");
    actor.socketHandRNode = PrefabRegistry::FindNodeByName(actor.prefab.rootNode, "socket_hand_r");

    // Attach hidden carry props to socket_carry so switching props is zero-allocation at runtime.
    if (actor.socketCarryNode) {
        for (const char* propId : {"crate_goods", "wheelbarrow", "flour_sack", "log_bundle"}) {
            if (auto propInst{registry.InstantiatePrefab(propId, scene, glm::vec3{0.0f}, 0.0f, 0.0f)}; propInst) {
                // Reparent from rootNodes into socketCarryNode
                auto& roots{scene.rootNodes};
                roots.erase(std::remove(roots.begin(), roots.end(), propInst->rootNode), roots.end());
                propInst->rootNode->translation = glm::vec3{0.0f, -0.18f, 0.12f};
                propInst->rootNode->scale = glm::vec3{0.0f};
                propInst->rootNode->UpdateLocalTransform();
                actor.socketCarryNode->children.push_back(propInst->rootNode);
                actor.carryPropNodes.emplace(propId, propInst->rootNode);
            }
        }
    }

    if (actor.socketHandRNode) {
        if (auto hInst{registry.InstantiatePrefab("hammer_tool", scene, glm::vec3{0.0f}, 0.0f, 0.0f)}; hInst) {
            auto& roots{scene.rootNodes};
            roots.erase(std::remove(roots.begin(), roots.end(), hInst->rootNode), roots.end());
            hInst->rootNode->scale = glm::vec3{0.0f};
            hInst->rootNode->UpdateLocalTransform();
            actor.socketHandRNode->children.push_back(hInst->rootNode);
            actor.hammerNode = hInst->rootNode;
        }
    }

    actors_.emplace(entityId, std::move(actor));
}

void VillagerAnim::RegisterAnimal(uint32_t entityId, std::string_view prefabId, InstantiatedPrefab prefab) {
    AnimatedActorVisual actor{};
    actor.sourcePrefabId = std::string{prefabId};
    actor.prefab = std::move(prefab);
    actor.animTime = static_cast<float>(entityId % 5) * 0.35f;
    actors_.emplace(entityId, std::move(actor));
}

void VillagerAnim::UnregisterActor(uint32_t entityId) {
    actors_.erase(entityId);
}

void VillagerAnim::EvaluateClipOnClonedNodes(AnimatedActorVisual& actor, std::string_view clipName,
                                             const PrefabRegistry& registry, bgl::scene::Scene& scene) {
    const PrefabEntry* entry{registry.FindPrefab(actor.sourcePrefabId)};
    if (!entry || !entry->sourceScene || entry->sourceScene->animations.empty()) {
        return;
    }

    const bgl::scene::Animation* clip{&entry->sourceScene->animations[0]};
    for (const auto& anim : entry->sourceScene->animations) {
        if (anim.name == clipName) {
            clip = &anim;
            break;
        }
    }
    if (clip->duration <= 0.0f) {
        return;
    }

    const float t{std::fmod(actor.animTime, clip->duration)};
    for (const auto& ch : clip->channels) {
        if (ch.samplerIndex >= clip->samplers.size()) {
            continue;
        }
        const auto mapIt{actor.prefab.sourceToTargetNodeIndex.find(ch.targetNodeIndex)};
        if (mapIt == actor.prefab.sourceToTargetNodeIndex.end()) {
            continue;
        }
        const int targetIdx{mapIt->second};
        if (targetIdx < 0 || static_cast<size_t>(targetIdx) >= scene.allNodes.size()) {
            continue;
        }
        auto& node{scene.allNodes[static_cast<size_t>(targetIdx)]};
        const auto& sampler{clip->samplers[ch.samplerIndex]};

        if (ch.path == bgl::scene::AnimationPath::Translation) {
            std::array<float, 3> val{};
            sampler.Sample(t, 3, ch.path, val);
            node->translation = {val[0], val[1], val[2]};
        } else if (ch.path == bgl::scene::AnimationPath::Rotation) {
            std::array<float, 4> val{};
            sampler.Sample(t, 4, ch.path, val);
            node->rotation = glm::normalize(glm::quat{val[3], val[0], val[1], val[2]});
        } else if (ch.path == bgl::scene::AnimationPath::Scale) {
            std::array<float, 3> val{};
            sampler.Sample(t, 3, ch.path, val);
            node->scale = {val[0], val[1], val[2]};
        }
        node->UpdateLocalTransform();
    }
}

void VillagerAnim::UpdateVillager(uint32_t entityId, const sim::VillagerEntity& simVillager, float dt,
                                  const PrefabRegistry& registry, bgl::scene::Scene& scene) {
    auto it{actors_.find(entityId)};
    if (it == actors_.end() || !it->second.prefab.rootNode) {
        return;
    }
    AnimatedActorVisual& actor{it->second};
    actor.animTime += dt;

    auto& root{actor.prefab.rootNode};
    root->translation = simVillager.position;
    root->rotation = glm::angleAxis(simVillager.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    root->UpdateLocalTransform();

    const std::string_view clip{ClipForVillagerState(simVillager.state, simVillager.carryingVisual)};
    EvaluateClipOnClonedNodes(actor, clip, registry, scene);

    for (auto& [propId, propNode] : actor.carryPropNodes) {
        const bool show{simVillager.carryingVisual && propId == simVillager.carryPropId};
        propNode->scale = show ? glm::vec3{1.0f} : glm::vec3{0.0f};
        propNode->UpdateLocalTransform();
    }
    if (actor.hammerNode) {
        const bool showHammer{simVillager.state == sim::VillagerState::PickUp && simVillager.isBuildDelivery};
        actor.hammerNode->scale = showHammer ? glm::vec3{1.0f} : glm::vec3{0.0f};
        actor.hammerNode->UpdateLocalTransform();
    }

    root->UpdateTransforms(glm::mat4{1.0f});
}

void VillagerAnim::UpdateAnimal(uint32_t entityId, const sim::AnimalEntity& simAnimal, float dt,
                                const PrefabRegistry& registry, bgl::scene::Scene& scene) {
    auto it{actors_.find(entityId)};
    if (it == actors_.end() || !it->second.prefab.rootNode) {
        return;
    }
    AnimatedActorVisual& actor{it->second};
    actor.animTime += dt;
    actor.prefab.rootNode->translation = simAnimal.position;
    actor.prefab.rootNode->rotation = glm::angleAxis(simAnimal.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    actor.prefab.rootNode->UpdateLocalTransform();
    EvaluateClipOnClonedNodes(actor, ClipForAnimal(simAnimal), registry, scene);
    actor.prefab.rootNode->UpdateTransforms(glm::mat4{1.0f});
}

void VillagerAnim::UpdateBuildingVisual(const std::shared_ptr<bgl::scene::SceneNode>& root,
                                        const sim::BuildingEntity& b, float dt) {
    if (!root) {
        return;
    }
    // Scale-bounce reveal after construction completion
    float scaleXZ{1.0f};
    float scaleY{1.0f};
    if (b.bounceTimer > 0.0f) {
        const float u{1.0f - (b.bounceTimer / 0.35f)};
        const float overshoot{1.0f + 0.22f * std::sin(u * 3.14159f)};
        scaleXZ = overshoot;
        scaleY = std::clamp(0.45f + 0.70f * u, 0.45f, 1.15f);
    }
    // Crop maturity scaling for wheat_field & vegetable_patch
    if (b.phase == sim::BuildingPhase::Active && (b.typeId == "wheat_field" || b.typeId == "vegetable_patch") &&
        b.durationSec > 0.0f) {
        const float growth{std::clamp(b.progressSec / b.durationSec, 0.0f, 1.0f)};
        scaleY *= (0.45f + 0.55f * growth);
    }
    root->scale = {scaleXZ, scaleY, scaleXZ};
    root->UpdateLocalTransform();

    if (b.phase == sim::BuildingPhase::Active && !b.paused && !b.rotatingNodeName.empty()) {
        if (auto part{PrefabRegistry::FindNodeByName(root, b.rotatingNodeName)}) {
            if (b.rotatingNodeName == "SailWheel") {
                part->rotation = glm::angleAxis(dt * 0.85f, glm::vec3{0.0f, 0.0f, 1.0f}) * part->rotation;
            } else if (b.rotatingNodeName == "WaterWheel") {
                part->rotation = glm::angleAxis(dt * 1.15f, glm::vec3{1.0f, 0.0f, 0.0f}) * part->rotation;
            } else if (b.rotatingNodeName == "CraneArm") {
                part->rotation = glm::angleAxis(std::sin(dt * 0.6f) * 0.35f, glm::vec3{0.0f, 1.0f, 0.0f}) *
                                 part->rotation;
            }
            part->UpdateLocalTransform();
        }
    }

    root->UpdateTransforms(glm::mat4{1.0f});
}

void VillagerAnim::Clear() noexcept {
    actors_.clear();
}

} // namespace medieval::render
