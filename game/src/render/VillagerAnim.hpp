/**
 * @file VillagerAnim.hpp
 * @brief Per-character independent skeletal clip evaluation, socket_carry prop attachment,
 *        rotating building parts (SailWheel/WaterWheel/CraneArm), and crop growth scaling.
 */
#ifndef MEDIEVAL_RENDER_VILLAGERANIM_HPP
#define MEDIEVAL_RENDER_VILLAGERANIM_HPP

#include "render/PrefabRegistry.hpp"
#include "scene/Scene.hpp"
#include "sim/GameTypes.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace medieval::render {

struct RestNodePose {
    int targetNodeIndex{-1};
    glm::vec3 translation{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};
};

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

class VillagerAnim {
public:
    void RegisterVillager(uint32_t entityId, std::string_view prefabId, InstantiatedPrefab prefab,
                          PrefabRegistry& registry, bgl::scene::Scene& scene);
    void RegisterAnimal(uint32_t entityId, std::string_view prefabId, InstantiatedPrefab prefab,
                        const PrefabRegistry* registry = nullptr);
    void UnregisterActor(uint32_t entityId);

    void UpdateVillager(uint32_t entityId, const sim::VillagerEntity& simVillager, float dt,
                        const PrefabRegistry& registry, bgl::scene::Scene& scene, bool isRaining = false,
                        const glm::vec3* camPos = nullptr, const bgl::core::Frustum* frustum = nullptr);
    void UpdateAnimal(uint32_t entityId, const sim::AnimalEntity& simAnimal, float dt, const PrefabRegistry& registry,
                      bgl::scene::Scene& scene, const glm::vec3* camPos = nullptr,
                      const bgl::core::Frustum* frustum = nullptr);

    static void UpdateBuildingVisual(const std::shared_ptr<bgl::scene::SceneNode>& root, const sim::BuildingEntity& b,
                                     float dt);

    void Clear() noexcept;

private:
    void EvaluateClipOnClonedNodes(AnimatedActorVisual& actor, std::string_view clipName,
                                   const PrefabRegistry& registry, bgl::scene::Scene& scene);
    void SampleClipIntoSceneNodes(const AnimatedActorVisual& actor, std::string_view clipName, float timeSec,
                                  const PrefabRegistry& registry, bgl::scene::Scene& scene);

    std::unordered_map<uint32_t, AnimatedActorVisual> actors_{};
    std::vector<RestNodePose> scratchPrevPose_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_VILLAGERANIM_HPP
