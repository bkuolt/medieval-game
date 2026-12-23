/**
 * @file SubtreeAnimator.hpp
 * @brief Per-instance skeletal clip evaluator with rest-pose reset, crossfades, animation LOD, and socket attachment.
 */
#ifndef BGL_SCENE_SUBTREEANIMATOR_HPP
#define BGL_SCENE_SUBTREEANIMATOR_HPP

#include "core/Types.hpp"
#include "scene/PrefabLibrary.hpp"
#include "scene/Scene.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bgl::scene {

/**
 * @struct AnimationLodPolicy
 * @brief Distance and frustum-based skeletal evaluation throttling parameters.
 */
struct AnimationLodPolicy {
    float cullRadiusM{2.0f};    ///< Bounding-sphere radius for frustum skip (`0` disables frustum culling).
    float fullRateDistM{18.0f}; ///< Evaluate every frame below this distance.
    float midRateDistM{38.0f};  ///< Evaluate ~30 Hz between `fullRateDistM` and `midRateDistM`.
    float farIntervalSec{0.08f}; ///< Evaluate interval beyond `midRateDistM`.
    float maxAnimDistM{75.0f};  ///< Pause evaluation completely beyond this distance (`0` = never pause).
};

/**
 * @class SubtreeAnimator
 * @brief Drives independent skeletal animation playback on cloned @ref InstantiatedPrefab node subtrees.
 */
class SubtreeAnimator {
public:
    /** @brief Registers an instantiated prefab actor and caches its rest-pose TRS transforms. */
    uint32_t RegisterActor(const PrefabEntry* sourcePrefab, const InstantiatedPrefab& instance, const Scene& scene,
                           float initialPhaseOffsetSec = 0.0f);

    /** @brief Registers an actor under an explicit caller-supplied `actorId`. */
    void RegisterActorWithId(uint32_t actorId, const PrefabEntry* sourcePrefab, const InstantiatedPrefab& instance,
                             const Scene& scene, float initialPhaseOffsetSec = 0.0f);

    void UnregisterActor(uint32_t actorId);
    void Clear() noexcept;

    /** @brief Switches active clip by name using a smooth rest-pose crossfade. */
    void PlayClip(uint32_t actorId, std::string_view clipName, float crossfadeSec = 0.18f, float speed = 1.0f);

    /** @brief Returns the currently active clip name for `actorId`, or empty view if unregistered. */
    [[nodiscard]] std::string_view ActiveClipName(uint32_t actorId) const noexcept;

    /**
     * @brief Advances clip timers and evaluates rest-pose + clip/crossfade into cloned scene nodes.
     * @return `true` if skeletal transforms were re-evaluated this call; `false` if throttled/culled by LOD.
     */
    bool UpdateActor(uint32_t actorId, float dt, Scene& scene, const glm::vec3& worldPos,
                     const AnimationLodPolicy& lod = {}, const glm::vec3* camPos = nullptr,
                     const core::Frustum* frustum = nullptr);

    /** @brief Attaches `propRoot` onto `socketNode` at `localOffset` and removes it from `scene.rootNodes`. */
    static void AttachPropToSocket(Scene& scene, const std::shared_ptr<SceneNode>& socketNode,
                                   const std::shared_ptr<SceneNode>& propRoot,
                                   const glm::vec3& localOffset = glm::vec3{0.0f});

private:
    struct RestNodePose {
        int targetNodeIndex{-1};
        glm::vec3 translation{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 scale{1.0f};
    };

    struct ActorState {
        const PrefabEntry* sourcePrefab{nullptr};
        InstantiatedPrefab instance{};
        std::vector<RestNodePose> restPoses{};
        std::string activeClip{};
        std::string prevClip{};
        float animTime{0.0f};
        float prevAnimTime{0.0f};
        float blendElapsed{0.18f};
        float blendDuration{0.18f};
        float speed{1.0f};
        float evalAccum{1.0f};
    };

    void SampleClipIntoNodes(const ActorState& actor, std::string_view clipName, float timeSec, Scene& scene) const;

    uint32_t nextActorId_{1u};
    std::unordered_map<uint32_t, ActorState> actors_{};
    std::vector<RestNodePose> scratchPrevPose_{};
};

} // namespace bgl::scene

#endif // BGL_SCENE_SUBTREEANIMATOR_HPP
