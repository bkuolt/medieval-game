/**
 * @file VillagerAnim.cpp
 * @brief Implementation of independent per-villager/animal skeletal animation and prop attachment.
 * @brief Game-side animation policy delegating clip evaluation, crossfade, and LOD to bgl::scene::SubtreeAnimator.
 */
#include "render/VillagerAnim.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace medieval::render {

namespace {

constexpr bgl::scene::AnimationLodPolicy kVillagerLod{
    .cullRadiusM = 2.2f,
    .fullRateDistM = 14.0f,
    .midRateDistM = 30.0f,
    .farIntervalSec = 0.066f,
    .maxAnimDistM = 0.0f,
};

constexpr bgl::scene::AnimationLodPolicy kAnimalLod{
    .cullRadiusM = 1.4f,
    .fullRateDistM = 13.0f,
    .midRateDistM = 25.0f,
    .farIntervalSec = 0.066f,
    .maxAnimDistM = 0.0f,
};

std::string_view ClipForVillagerState(const sim::VillagerEntity& v) noexcept {
    switch (v.state) {
    case sim::VillagerState::WalkToPickup:
        return "Walk";
    case sim::VillagerState::WalkToDropoff:
        if (!v.carryingVisual)
            return "Walk";
        return (v.carryPropId == "wheelbarrow") ? "WalkPush" : "WalkCarry";
    case sim::VillagerState::PickUp:
    case sim::VillagerState::DropOff:
        return "Work";
    default:
        if (!v.path.empty())
            return "Walk";
        if (v.workingAtSlot) {
            if (v.carryPropId == "axe_tool")
                return "AxeChop";
            if (v.role == sim::VillagerRole::Farmer)
                return "SowHarvest";
            return "Work";
        }
        return (v.id % 5u == 0u) ? "Sit" : ((v.id % 3u == 0u) ? "Talk" : "Idle");
    }
}

void CacheRestPoses(AnimatedActorVisual& actor, const PrefabRegistry* registry, const bgl::scene::Scene& scene) {
    if (registry) {
        actor.cachedEntry = registry->FindPrefab(actor.sourcePrefabId);
    }
    actor.restPoses.clear();
    actor.restPoses.reserve(actor.prefab.sourceToTargetNodeIndex.size());
    for (const auto& [srcIdx, dstIdx] : actor.prefab.sourceToTargetNodeIndex) {
        if (dstIdx >= 0 && static_cast<size_t>(dstIdx) < scene.allNodes.size() &&
            scene.allNodes[static_cast<size_t>(dstIdx)]) {
            const auto& n{scene.allNodes[static_cast<size_t>(dstIdx)]};
            actor.restPoses.push_back(RestNodePose{
                .targetNodeIndex = dstIdx,
                .translation = n->translation,
                .rotation = n->rotation,
                .scale = n->scale,
            });
        }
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
    actor.animEvalAccum = 1.0f;
    if (actor.prefab.rootNode) {
        actor.prefab.rootNode->isDynamic = true;
    actor.rootNode = prefab.rootNode;
    if (actor.rootNode) {
        actor.rootNode->isDynamic = true;
    }

    actor.socketCarryNode = PrefabRegistry::FindNodeByName(actor.prefab.rootNode, "socket_carry");
    actor.socketPushNode = PrefabRegistry::FindNodeByName(actor.prefab.rootNode, "socket_push");
    actor.socketHandRNode = PrefabRegistry::FindNodeByName(actor.prefab.rootNode, "socket_hand_r");
    actor.socketHandLNode = PrefabRegistry::FindNodeByName(actor.prefab.rootNode, "socket_hand_l");
    actor.socketCarryNode = PrefabRegistry::FindNodeByName(actor.rootNode, "socket_carry");
    actor.socketPushNode = PrefabRegistry::FindNodeByName(actor.rootNode, "socket_push");
    actor.socketHandRNode = PrefabRegistry::FindNodeByName(actor.rootNode, "socket_hand_r");
    actor.socketHandLNode = PrefabRegistry::FindNodeByName(actor.rootNode, "socket_hand_l");

    auto reparentZero{[&scene](const std::shared_ptr<bgl::scene::SceneNode>& parent,
                               const std::shared_ptr<bgl::scene::SceneNode>& child, const glm::vec3& offset) {
        auto& roots{scene.rootNodes};
        roots.erase(std::remove(roots.begin(), roots.end(), child), roots.end());
        child->translation = offset;
        child->scale = glm::vec3{0.0f};
        child->UpdateLocalTransform();
        parent->children.push_back(child);
    }};
    auto attachHidden = [&](const std::shared_ptr<bgl::scene::SceneNode>& socket,
                            const std::shared_ptr<bgl::scene::SceneNode>& prop, const glm::vec3& offset) {
        bgl::scene::SubtreeAnimator::AttachPropToSocket(scene, socket, prop, offset);
        if (prop) {
            prop->scale = glm::vec3{0.0f};
            prop->UpdateLocalTransform();
        }
    };

    if (actor.socketCarryNode) {
        for (const char* propId : {"crate_goods", "flour_sack", "log_bundle", "bread_basket"}) {
            if (auto propInst{registry.InstantiatePrefab(propId, scene, glm::vec3{0.0f}, 0.0f, 0.0f)}; propInst) {
                reparentZero(actor.socketCarryNode, propInst->rootNode, glm::vec3{0.0f, -0.18f, 0.12f});
                attachHidden(actor.socketCarryNode, propInst->rootNode, glm::vec3{0.0f, -0.18f, 0.12f});
                actor.carryPropNodes.emplace(propId, propInst->rootNode);
            }
        }
    }

    // Ground-level wheelbarrow pushed in front on socket_push
    if (actor.socketPushNode) {
        if (auto wbInst{registry.InstantiatePrefab("wheelbarrow", scene, glm::vec3{0.0f}, 0.0f, 0.0f)}; wbInst) {
            reparentZero(actor.socketPushNode, wbInst->rootNode, glm::vec3{0.0f});
            attachHidden(actor.socketPushNode, wbInst->rootNode, glm::vec3{0.0f});
            actor.wheelbarrowWheelNode = PrefabRegistry::FindNodeByName(wbInst->rootNode, "Wheel");
            actor.carryPropNodes.emplace("wheelbarrow", wbInst->rootNode);
        }
    }

    if (actor.socketHandRNode) {
        for (const char* toolId : {"hammer_tool", "axe_tool", "scythe_tool"}) {
            if (auto tInst{registry.InstantiatePrefab(toolId, scene, glm::vec3{0.0f}, 0.0f, 0.0f)}; tInst) {
                reparentZero(actor.socketHandRNode, tInst->rootNode, glm::vec3{0.0f});
                attachHidden(actor.socketHandRNode, tInst->rootNode, glm::vec3{0.0f});
                actor.handToolNodes.emplace(toolId, tInst->rootNode);
            }
        }
    }

    if (actor.socketHandLNode) {
        if (auto uInst{registry.InstantiatePrefab("umbrella_prop", scene, glm::vec3{0.0f}, 0.0f, 0.0f)}; uInst) {
            reparentZero(actor.socketHandLNode, uInst->rootNode, glm::vec3{-0.05f, 0.45f, 0.05f});
            attachHidden(actor.socketHandLNode, uInst->rootNode, glm::vec3{-0.05f, 0.45f, 0.05f});
            actor.umbrellaNode = uInst->rootNode;
        }
    }

    CacheRestPoses(actor, &registry, scene);
    const PrefabEntry* entry{registry.FindPrefab(prefabId)};
    animator_.RegisterActorWithId(entityId, entry ? entry->base : nullptr, prefab, scene,
                                  static_cast<float>(entityId % 7u) * 0.27f);
    actors_.emplace(entityId, std::move(actor));
}

void VillagerAnim::RegisterAnimal(uint32_t entityId, std::string_view prefabId, InstantiatedPrefab prefab,
                                  const PrefabRegistry* registry) {
                                  const PrefabRegistry* registry, const bgl::scene::Scene& scene) {
    AnimatedActorVisual actor{};
    actor.sourcePrefabId = std::string{prefabId};
    actor.prefab = std::move(prefab);
    actor.animTime = static_cast<float>(entityId % 5) * 0.35f;
    actor.animEvalAccum = 1.0f;
    if (actor.prefab.rootNode) {
        actor.prefab.rootNode->isDynamic = true;
    actor.rootNode = prefab.rootNode;
    if (actor.rootNode) {
        actor.rootNode->isDynamic = true;
    }
    if (registry) {
        actor.cachedEntry = registry->FindPrefab(prefabId);
    }
    const PrefabEntry* entry{registry ? registry->FindPrefab(prefabId) : nullptr};
    animator_.RegisterActorWithId(entityId, entry ? entry->base : nullptr, prefab, scene,
                                  static_cast<float>(entityId % 5u) * 0.35f);
    actors_.emplace(entityId, std::move(actor));
}

void VillagerAnim::UnregisterActor(uint32_t entityId) {
    animator_.UnregisterActor(entityId);
    actors_.erase(entityId);
}

void VillagerAnim::SampleClipIntoSceneNodes(const AnimatedActorVisual& actor, std::string_view clipName, float timeSec,
                                            const PrefabRegistry& registry, bgl::scene::Scene& scene) {
    const PrefabEntry* entry{actor.cachedEntry ? actor.cachedEntry : registry.FindPrefab(actor.sourcePrefabId)};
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

    const float t{std::fmod(std::max(0.0f, timeSec), clip->duration)};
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

void VillagerAnim::EvaluateClipOnClonedNodes(AnimatedActorVisual& actor, std::string_view clipName,
                                             const PrefabRegistry& registry, bgl::scene::Scene& scene) {
    constexpr float kBlendDuration{0.18f};
    if (actor.activeClipName != clipName) {
        if (!actor.activeClipName.empty()) {
            actor.prevClipName = actor.activeClipName;
            actor.prevAnimTime = actor.animTime;
            actor.blendTime = 0.0f;
        } else {
            actor.blendTime = kBlendDuration;
        }
        actor.activeClipName = std::string{clipName};
    }

    auto resetToRest = [&]() {
        for (const auto& rp : actor.restPoses) {
            auto& node{scene.allNodes[static_cast<size_t>(rp.targetNodeIndex)]};
            node->translation = rp.translation;
            node->rotation = rp.rotation;
            node->scale = rp.scale;
            node->UpdateLocalTransform();
        }
    };

    if (actor.blendTime < kBlendDuration && !actor.prevClipName.empty() && !actor.restPoses.empty()) {
        resetToRest();
        SampleClipIntoSceneNodes(actor, actor.prevClipName, actor.prevAnimTime, registry, scene);
        scratchPrevPose_.resize(actor.restPoses.size());
        for (size_t i{0}; i < actor.restPoses.size(); ++i) {
            const int dstIdx{actor.restPoses[i].targetNodeIndex};
            const auto& node{scene.allNodes[static_cast<size_t>(dstIdx)]};
            scratchPrevPose_[i] = {dstIdx, node->translation, node->rotation, node->scale};
        }

        resetToRest();
        SampleClipIntoSceneNodes(actor, actor.activeClipName, actor.animTime, registry, scene);

        const float w{std::clamp(actor.blendTime / kBlendDuration, 0.0f, 1.0f)};
        for (const auto& prev : scratchPrevPose_) {
            auto& node{scene.allNodes[static_cast<size_t>(prev.targetNodeIndex)]};
            node->translation = glm::mix(prev.translation, node->translation, w);
            // Shortest-arc slerp
            glm::quat targetQ{node->rotation};
            if (glm::dot(prev.rotation, targetQ) < 0.0f) {
                targetQ = -targetQ;
            }
            node->rotation = glm::normalize(glm::slerp(prev.rotation, targetQ, w));
            node->scale = glm::mix(prev.scale, node->scale, w);
            node->UpdateLocalTransform();
        }
        return;
    }

    if (!actor.restPoses.empty()) {
        resetToRest();
    }
    SampleClipIntoSceneNodes(actor, actor.activeClipName, actor.animTime, registry, scene);
}

void VillagerAnim::UpdateVillager(uint32_t entityId, const sim::VillagerEntity& simVillager, float dt,
                                  const PrefabRegistry& registry, bgl::scene::Scene& scene, bool isRaining,
                                  const PrefabRegistry&, bgl::scene::Scene& scene, bool isRaining,
                                  const glm::vec3* camPos, const bgl::core::Frustum* frustum) {
    auto it{actors_.find(entityId)};
    if (it == actors_.end() || !it->second.prefab.rootNode) {
    if (it == actors_.end() || !it->second.rootNode) {
        return;
    }
    AnimatedActorVisual& actor{it->second};
    actor.animTime += dt;
    actor.prevAnimTime += dt;
    actor.blendTime += dt;
    actor.animEvalAccum += dt;
    actor.rootNode->translation = simVillager.position;
    actor.rootNode->rotation = glm::angleAxis(simVillager.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    actor.rootNode->UpdateLocalTransform();

    auto& root{actor.prefab.rootNode};
    root->translation = simVillager.position;
    root->rotation = glm::angleAxis(simVillager.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    root->UpdateLocalTransform();

    // Anim-LOD & frustum-skip: keep root position exact every frame, throttle 20-bone pose sampling at distance
    float evalPeriod{0.0f};
    if (frustum) {
        const bgl::core::AABB box{simVillager.position - glm::vec3{1.0f, 0.1f, 1.0f},
                                  simVillager.position + glm::vec3{1.0f, 2.2f, 1.0f}};
        if (!frustum->IntersectsAABB(box)) {
            evalPeriod = 0.25f;
        }
    }
    if (evalPeriod == 0.0f && camPos) {
        const glm::vec3 d{*camPos - simVillager.position};
        const float dSq{glm::dot(d, d)};
        if (dSq > 2304.0f) { // > 48m
            evalPeriod = 0.20f;
        } else if (dSq > 900.0f) { // > 30m: 15 Hz
            evalPeriod = 0.066f;
        } else if (dSq > 196.0f) { // > 14m: 30 Hz
            evalPeriod = 0.033f;
        }
    }
    if (actor.animEvalAccum < evalPeriod) {
        root->UpdateTransforms(glm::mat4{1.0f});
    const std::string_view clip{ClipForVillagerState(simVillager)};
    animator_.PlayClip(entityId, clip, 0.18f);
    if (!animator_.UpdateActor(entityId, dt, scene, simVillager.position, kVillagerLod, camPos, frustum)) {
        actor.rootNode->UpdateTransforms(glm::mat4{1.0f});
        return;
    }
    actor.animEvalAccum = 0.0f;

    const std::string_view clip{ClipForVillagerState(simVillager)};
    EvaluateClipOnClonedNodes(actor, clip, registry, scene);

    for (auto& [propId, propNode] : actor.carryPropNodes) {
        const bool show{simVillager.carryingVisual && propId == simVillager.carryPropId};
        propNode->scale = show ? glm::vec3{1.0f} : glm::vec3{0.0f};
        propNode->UpdateLocalTransform();
    }
    if (actor.wheelbarrowWheelNode && simVillager.carryingVisual && simVillager.carryPropId == "wheelbarrow") {
        actor.wheelbarrowWheelNode->rotation =
            glm::angleAxis(dt * simVillager.speedMps * 2.8f, glm::vec3{1.0f, 0.0f, 0.0f}) *
            actor.wheelbarrowWheelNode->rotation;
        actor.wheelbarrowWheelNode->UpdateLocalTransform();
    }

    const bool isWorking{simVillager.workingAtSlot ||
                         (simVillager.state == sim::VillagerState::PickUp && simVillager.isBuildDelivery)};
    std::string_view activeTool{};
    if (isWorking) {
        if (simVillager.role == sim::VillagerRole::Builder || simVillager.isBuildDelivery) {
            activeTool = "hammer_tool";
        } else if (simVillager.role == sim::VillagerRole::Farmer) {
            activeTool = "scythe_tool";
        } else {
            activeTool = "axe_tool";
        }
    }
    for (auto& [toolId, toolNode] : actor.handToolNodes) {
        toolNode->scale = (toolId == activeTool) ? glm::vec3{1.0f} : glm::vec3{0.0f};
        toolNode->UpdateLocalTransform();
    }
    if (actor.umbrellaNode) {
        const bool showUmbrella{isRaining && !simVillager.carryingVisual &&
                                (simVillager.state != sim::VillagerState::Idle || !simVillager.path.empty())};
        actor.umbrellaNode->scale = showUmbrella ? glm::vec3{0.92f} : glm::vec3{0.0f};
        actor.umbrellaNode->UpdateLocalTransform();
    }

    root->UpdateTransforms(glm::mat4{1.0f});
    actor.rootNode->UpdateTransforms(glm::mat4{1.0f});
}

void VillagerAnim::UpdateAnimal(uint32_t entityId, const sim::AnimalEntity& simAnimal, float dt,
                                const PrefabRegistry& registry, bgl::scene::Scene& scene, const glm::vec3* camPos,
                                const PrefabRegistry&, bgl::scene::Scene& scene, const glm::vec3* camPos,
                                const bgl::core::Frustum* frustum) {
    auto it{actors_.find(entityId)};
    if (it == actors_.end() || !it->second.prefab.rootNode) {
    if (it == actors_.end() || !it->second.rootNode) {
        return;
    }
    AnimatedActorVisual& actor{it->second};
    actor.animTime += dt;
    actor.prevAnimTime += dt;
    actor.blendTime += dt;
    actor.animEvalAccum += dt;
    actor.prefab.rootNode->translation = simAnimal.position;
    actor.prefab.rootNode->rotation = glm::angleAxis(simAnimal.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    actor.prefab.rootNode->UpdateLocalTransform();
    actor.rootNode->translation = simAnimal.position;
    actor.rootNode->rotation = glm::angleAxis(simAnimal.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    actor.rootNode->UpdateLocalTransform();

    float evalPeriod{0.0f};
    if (frustum) {
        const bgl::core::AABB box{simAnimal.position - glm::vec3{0.8f, 0.1f, 0.8f},
                                  simAnimal.position + glm::vec3{0.8f, 1.2f, 0.8f}};
        if (!frustum->IntersectsAABB(box)) {
            evalPeriod = 0.25f;
        }
    }
    if (evalPeriod == 0.0f && camPos) {
        const glm::vec3 d{*camPos - simAnimal.position};
        const float dSq{glm::dot(d, d)};
        if (dSq > 1600.0f) {
            evalPeriod = 0.20f;
        } else if (dSq > 625.0f) {
            evalPeriod = 0.066f;
        } else if (dSq > 169.0f) {
            evalPeriod = 0.033f;
        }
    }
    if (actor.animEvalAccum < evalPeriod) {
        actor.prefab.rootNode->UpdateTransforms(glm::mat4{1.0f});
        return;
    }
    actor.animEvalAccum = 0.0f;

    EvaluateClipOnClonedNodes(actor, ClipForAnimal(simAnimal), registry, scene);
    actor.prefab.rootNode->UpdateTransforms(glm::mat4{1.0f});
    animator_.PlayClip(entityId, ClipForAnimal(simAnimal), 0.18f);
    (void)animator_.UpdateActor(entityId, dt, scene, simAnimal.position, kAnimalLod, camPos, frustum);
    actor.rootNode->UpdateTransforms(glm::mat4{1.0f});
}

void VillagerAnim::UpdateBuildingVisual(const std::shared_ptr<bgl::scene::SceneNode>& root,
                                        const sim::BuildingEntity& b, float dt) {
    if (!root) {
        return;
    }
    // Growing multi-stage construction progress
    const bool isConstructing{b.phase == sim::BuildingPhase::Constructing};
    const float buildScaleY{
        isConstructing ? std::lerp(0.15f, 1.0f, std::clamp(b.progressSec / std::max(0.01f, b.durationSec), 0.0f, 1.0f))
                       : 1.0f};
    if (auto meshNode{PrefabRegistry::FindNodeByName(root, "BuildingMesh")}) {
        meshNode->scale = {1.0f, buildScaleY, 1.0f};
        meshNode->UpdateLocalTransform();
    }
    if (auto scaffold{PrefabRegistry::FindNodeByName(root, "ConstructionScaffold")}) {
        scaffold->scale = glm::vec3{isConstructing ? 1.0f : 0.0f};
        scaffold->UpdateLocalTransform();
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
                part->rotation =
                    glm::angleAxis(std::sin(dt * 0.6f) * 0.35f, glm::vec3{0.0f, 1.0f, 0.0f}) * part->rotation;
            }
            part->UpdateLocalTransform();
        }
    }

    // Visible doorway stockpile stack scaled gently by stored outputs
    if (auto stock{PrefabRegistry::FindNodeByName(root, "DoorwayStockpile")}) {
        uint32_t outSum{0};
        for (uint32_t q : b.outputs)
            outSum += q;
        const float s{(b.phase == sim::BuildingPhase::Active && outSum > 0)
                          ? std::clamp(0.65f + 0.12f * static_cast<float>(outSum), 0.65f, 1.15f)
                          : 0.0f};
        stock->scale = glm::vec3{s};
        stock->UpdateLocalTransform();
    }

    root->UpdateTransforms(glm::mat4{1.0f});
}

void VillagerAnim::Clear() noexcept {
    animator_.Clear();
    actors_.clear();
}

} // namespace medieval::render
