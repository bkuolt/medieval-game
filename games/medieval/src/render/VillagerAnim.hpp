/**
 * @file VillagerAnim.hpp
 * @brief Per-character independent skeletal clip evaluation, socket_carry prop attachment,
 *        rotating building parts (SailWheel/WaterWheel/CraneArm), and crop growth scaling.
 * @brief Game-side animation adapter delegating skeletal playback and LOD to `bgl::scene::SubtreeAnimator`.
 */
#ifndef MEDIEVAL_RENDER_VILLAGERANIM_HPP
#define MEDIEVAL_RENDER_VILLAGERANIM_HPP

#include "render/PrefabRegistry.hpp"
#include "scene/Scene.hpp"
#include "scene/SubtreeAnimator.hpp"
#include "sim/GameTypes.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace medieval::render {

/**
 * @brief Cached rest-pose TRS transform for a cloned skeleton node inside an animated actor.
 */
struct RestNodePose {
    int targetNodeIndex{-1};                    ///< Index inside the actor's cloned scene-node list.
    glm::vec3 translation{0.0f};                ///< Rest-pose local translation.
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; ///< Rest-pose local rotation quaternion.
    glm::vec3 scale{1.0f};                      ///< Rest-pose local scale.
};

/**
 * @brief Per-entity animation playback state, crossfade history, and socket-attached prop references.
 */
struct AnimatedActorVisual {
    InstantiatedPrefab prefab{};
    std::string sourcePrefabId{};
    const PrefabEntry* cachedEntry{nullptr};
    std::vector<RestNodePose> restPoses{};
    std::string activeClipName{};
    std::string prevClipName{};
    float animTime{0.0f};
    float prevAnimTime{0.0f};
    float blendTime{0.18f};
    float animEvalAccum{0.0f};
    std::shared_ptr<bgl::scene::SceneNode> socketCarryNode{};
    std::shared_ptr<bgl::scene::SceneNode> socketPushNode{};
    std::shared_ptr<bgl::scene::SceneNode> socketHandRNode{};
    std::shared_ptr<bgl::scene::SceneNode> socketHandLNode{};
    std::unordered_map<std::string, std::shared_ptr<bgl::scene::SceneNode>> carryPropNodes{};
    std::unordered_map<std::string, std::shared_ptr<bgl::scene::SceneNode>> handToolNodes{};
    std::shared_ptr<bgl::scene::SceneNode> umbrellaNode{};
    std::shared_ptr<bgl::scene::SceneNode> wheelbarrowWheelNode{};
};

/**
 * @class VillagerAnim
 * @brief Drives independent skeletal clips with 0.18 s crossfades, animation LOD, socket props,
 *        and staged building growth / rotating sub-parts (`SailWheel`, `WaterWheel`, `CraneArm`).
 * @brief Maps simulation states to clip names and socket props, delegating skeletal eval to `SubtreeAnimator`.
 */
class VillagerAnim {
public:
    /** @brief Registers a villager prefab instance and attaches carry/tool/umbrella socket props. */
    void RegisterVillager(uint32_t entityId, std::string_view prefabId, InstantiatedPrefab prefab,
                          PrefabRegistry& registry, bgl::scene::Scene& scene);
    /** @brief Registers an ambient village animal prefab instance for independent clip evaluation. */
    void RegisterAnimal(uint32_t entityId, std::string_view prefabId, InstantiatedPrefab prefab,
                        const PrefabRegistry* registry = nullptr);
    /** @brief Removes an actor's animation state by entity ID. */
                        const PrefabRegistry* registry = nullptr, const bgl::scene::Scene* scene = nullptr);
    void UnregisterActor(uint32_t entityId);

    /** @brief Updates a villager's world transform, clip crossfade, socket visibility, and animation LOD. */
    void UpdateVillager(uint32_t entityId, const sim::VillagerEntity& simVillager, float dt,
                        const PrefabRegistry& registry, bgl::scene::Scene& scene, bool isRaining = false,
                        const glm::vec3* camPos = nullptr, const bgl::core::Frustum* frustum = nullptr);
    /** @brief Updates an animal's world transform, clip playback, and animation LOD. */
    void UpdateAnimal(uint32_t entityId, const sim::AnimalEntity& simAnimal, float dt, const PrefabRegistry& registry,
                      bgl::scene::Scene& scene, const glm::vec3* camPos = nullptr,
                      const bgl::core::Frustum* frustum = nullptr);

    /** @brief Animates rotating building wheels/cranes, crop growth scaling, and construction scaffolding. */
    static void UpdateBuildingVisual(const std::shared_ptr<bgl::scene::SceneNode>& root, const sim::BuildingEntity& b,
                                     float dt);

    /** @brief Clears all registered actor animation states. */
    void Clear() noexcept;

private:
    void EvaluateClipOnClonedNodes(AnimatedActorVisual& actor, std::string_view clipName,
                                   const PrefabRegistry& registry, bgl::scene::Scene& scene);
    void SampleClipIntoSceneNodes(const AnimatedActorVisual& actor, std::string_view clipName, float timeSec,
                                  const PrefabRegistry& registry, bgl::scene::Scene& scene);

    bgl::scene::SubtreeAnimator animator_{};
    std::unordered_map<uint32_t, AnimatedActorVisual> actors_{};
    std::vector<RestNodePose> scratchPrevPose_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_VILLAGERANIM_HPP
