/**
 * @file PrefabLibrary.hpp
 * @brief Central multi-GLB prefab loader, scene registration/remapping, independent skin cloning,
 *        and spatially clustered GPU instancing library shared across all games.
 */
#ifndef BGL_SCENE_PREFABLIBRARY_HPP
#define BGL_SCENE_PREFABLIBRARY_HPP

#include "core/Types.hpp"
#include "scene/AssetManager.hpp"
#include "scene/FastGltfLoader.hpp"
#include "scene/Scene.hpp"
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bgl::scene {

/**
 * @struct PrefabEntry
 * @brief Loaded source scene metadata stored in @ref PrefabLibrary.
 */
struct PrefabEntry {
    std::string id{};
    std::string resolvedPath{};
    std::shared_ptr<Scene> sourceScene{};
};

/**
 * @struct MaterialOverrideRule
 * @brief Predicate + mutator pair used to selectively clone and tint/customize prefab materials per instance.
 */
struct MaterialOverrideRule {
    std::function<bool(const Material&)> predicate{};
    std::function<void(Material&)> mutate{};
};

/**
 * @struct InstantiateOptions
 * @brief Transform, visibility, shadow, and material override settings for @ref PrefabLibrary::Instantiate.
 */
struct InstantiateOptions {
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};
    std::string_view instanceName{};
    bool isDynamic{false};
    bool castsShadow{true};
    bool canOcclude{true};
    float maxRenderDistance{0.0f};
    int overrideMaterialIndex{-1};                      ///< Replaces all mesh primitive materials when >= 0.
    std::span<const MaterialOverrideRule> materialRules{}; ///< Selective material clone & mutate rules.
};

/**
 * @struct InstantiatedPrefab
 * @brief Returned handles and node/skin mapping created by @ref PrefabLibrary::Instantiate.
 */
struct InstantiatedPrefab {
    std::shared_ptr<SceneNode> rootNode{};
    std::vector<int> clonedNodeIndices{};
    std::vector<int> clonedSkinIndices{};
    std::unordered_map<int, int> sourceToTargetNodeIndex{};
};

/**
 * @struct ClusterInstance
 * @brief Transform and custom per-instance payload for @ref PrefabLibrary::InstantiateClustered.
 */
struct ClusterInstance {
    glm::vec3 position{0.0f};
    float yawRad{0.0f};
    glm::vec3 eulerTiltRad{0.0f}; ///< Optional X and Z tilt in radians.
    float scale{1.0f};
    glm::vec4 customData{1.0f, 1.0f, 1.0f, 0.0f}; ///< RGB linear tint, A wind phase.
};

/**
 * @struct ClusterOptions
 * @brief Spatial grid partitioning parameters for GPU-instanced prefab batches.
 */
struct ClusterOptions {
    float cellSizeM{24.0f};
    float innerRadiusM{0.0f};     ///< Optional radius around origin using `innerCellSizeM` cells.
    float innerCellSizeM{16.0f};
    float maxRenderDistance{0.0f};
    bool castsShadow{true};
    bool generateTintAndWindPhase{false}; ///< Deterministically derives RGB tint + wind phase from XZ when true.
    std::string_view namePrefix{"Cluster"};
};

/**
 * @class PrefabLibrary
 * @brief Reusable glTF/GLB prefab cache supporting multi-scene registration, material remapping,
 *        independent skeletal skin cloning, and spatially clustered GPU instancing.
 */
class PrefabLibrary {
public:
    explicit PrefabLibrary(AssetManager& assetManager);

    /** @brief Loads a glTF/GLB prefab from a filesystem path, `file://`, `http(s)://`, or VFS URI. */
    core::Result<void> Load(std::string_view id, std::string_view uriOrPath);

    /** @brief Registers an already-constructed scene directly as a prefab (handy for procedural/test prefabs). */
    core::Result<void> RegisterSourceScene(std::string_view id, std::shared_ptr<Scene> sourceScene,
                                           std::string_view resolvedPath = {});

    [[nodiscard]] bool Has(std::string_view id) const noexcept;
    [[nodiscard]] const PrefabEntry* Find(std::string_view id) const noexcept;

    /** @brief Ensures images, materials (all 10 texture indices remapped), and meshes exist in `targetScene`. */
    core::Result<void> RegisterInScene(std::string_view id, Scene& targetScene);

    /** @brief Places one instance into `targetScene` (cloning skeletons independently when skinned). */
    core::Result<InstantiatedPrefab> Instantiate(std::string_view id, Scene& targetScene,
                                                 const InstantiateOptions& opts = {});

    /** @brief Groups `instances` into spatial cells and creates GPU-instanced cluster nodes in `targetScene`. */
    core::Result<std::vector<std::shared_ptr<SceneNode>>>
    InstantiateClustered(std::string_view id, Scene& targetScene, std::span<const ClusterInstance> instances,
                         const ClusterOptions& opts = {});

    /** @brief Clears cached target-scene registrations (call when creating/rebuilding a master scene). */
    void ResetRegistrations() noexcept;

    /** @brief Unloads all cached prefabs and scene registrations. */
    void Clear() noexcept;

private:
    struct SceneRegistration {
        std::unordered_map<const Mesh*, std::shared_ptr<Mesh>> meshMap{};
        std::vector<std::shared_ptr<Mesh>> registeredMeshes{};
    };

    struct StoredPrefab {
        PrefabEntry entry{};
        std::unordered_map<const Scene*, SceneRegistration> registrations{};
    };

    std::shared_ptr<SceneNode>
    CloneSubtree(const SceneRegistration& reg, const std::shared_ptr<SceneNode>& srcNode, Scene& targetScene,
                 const InstantiateOptions& opts, const std::unordered_map<int, int>* matRemap,
                 std::unordered_map<int, int>& sourceToTargetNodeIndex, std::vector<int>& outClonedNodeIndices,
                 std::vector<std::shared_ptr<SceneNode>>& outSkinnedNodes);

    FastGltfLoader loader_;
    std::unordered_map<std::string, StoredPrefab> prefabs_{};
};

} // namespace bgl::scene

#endif // BGL_SCENE_PREFABLIBRARY_HPP
