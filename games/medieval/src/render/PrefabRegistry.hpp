/**
 * @file PrefabRegistry.hpp
 * @brief Loads glTF/GLB prefabs once via FastGltfLoader and instantiates shared-mesh nodes and
 *        independently skinned character hierarchies into a master bgl::scene::Scene.
 * @brief Thin game-side adapter over @ref bgl::scene::PrefabLibrary adding smoke-anchor metadata and path resolution.
 */
#ifndef MEDIEVAL_RENDER_PREFABREGISTRY_HPP
#define MEDIEVAL_RENDER_PREFABREGISTRY_HPP

#include "core/Types.hpp"
#include "scene/FastGltfLoader.hpp"
#include "scene/PrefabLibrary.hpp"
#include "scene/Scene.hpp"
#include <filesystem>
#include <glm/glm.hpp>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace medieval::render {

using InstantiatedPrefab = bgl::scene::InstantiatedPrefab;

/**
 * @brief Resolves a repository-relative asset path from either repo root or build subdirectory.
 */
[[nodiscard]] std::string ResolveAssetPath(std::string_view relativePath);

/**
 * @struct InstantiatedPrefab
 * @brief Handle metadata returned when a prefab is placed into the master scene.
 */
struct InstantiatedPrefab {
    std::shared_ptr<bgl::scene::SceneNode> rootNode{};
    std::vector<int> clonedNodeIndices{};
    std::vector<int> clonedSkinIndices{};
    std::unordered_map<int, int> sourceToTargetNodeIndex{};
};

/**
 * @struct PrefabEntry
 * @brief Cached source scene and target-scene material/mesh registrations for one prefab ID.
 */
/**
 * @struct PrefabEntry
 * @brief Lightweight metadata wrapping a @ref bgl::scene::PrefabEntry with extracted chimney smoke anchors.
 */
struct PrefabEntry {
    std::string id{};
    std::string resolvedPath{};
    std::shared_ptr<bgl::scene::Scene> sourceScene{};
    std::vector<std::shared_ptr<bgl::scene::Mesh>> registeredMeshes{};
    std::unordered_map<const bgl::scene::Mesh*, std::shared_ptr<bgl::scene::Mesh>> meshMap{};
    const bgl::scene::PrefabEntry* base{nullptr};
    std::vector<glm::vec3> smokeAnchorLocals{};
    bool registeredInTarget{false};
};

/**
 * @class PrefabRegistry
 * @brief Central cache for multi-GLB prefab loading, texture/material remapping, and zero-copy instancing.
 * @brief Thin adapter delegating prefab loading, material remapping, skin cloning, and clustered instancing to
 *        @ref bgl::scene::PrefabLibrary.
 */
class PrefabRegistry {
public:
    explicit PrefabRegistry(bgl::scene::AssetManager& assetManager);

    /**
     * @brief Loads a GLB/glTF asset once and stores it under `id`.
     */
    bgl::core::Result<void> LoadPrefab(std::string_view id, std::string_view relativePath);

    /**
     * @brief Checks whether a prefab ID has been loaded.
     */
    [[nodiscard]] bool HasPrefab(std::string_view id) const noexcept;

    /**
     * @brief Returns metadata for a loaded prefab, or nullptr if missing.
     */
    [[nodiscard]] const PrefabEntry* FindPrefab(std::string_view id) const noexcept;

    /**
     * @brief Ensures a prefab's CPU images, materials, and shared meshes are registered into `targetScene`.
     *        Resizes `targetScene.gpuTextures` to match `targetScene.cpuImages.size()` per PipelineScene contract.
     */
    bgl::core::Result<void> RegisterInScene(std::string_view id, bgl::scene::Scene& targetScene);

    /**
     * @brief Instantiates a loaded prefab into `targetScene` at the given transform.
     *        Skinned prefabs receive cloned skeleton nodes and independent Skin entries.
     */
    bgl::core::Result<InstantiatedPrefab> InstantiatePrefab(std::string_view id, bgl::scene::Scene& targetScene,
                                                            const glm::vec3& position, float rotYRad = 0.0f,
                                                            float uniformScale = 1.0f,
                                                            std::string_view instanceName = {});

    /**
     * @brief Finds a named child node recursively inside a cloned node subtree.
     */
    bgl::core::Result<std::vector<std::shared_ptr<bgl::scene::SceneNode>>>
    InstantiateClustered(std::string_view id, bgl::scene::Scene& targetScene,
                         std::span<const bgl::scene::ClusterInstance> instances,
                         const bgl::scene::ClusterOptions& opts = {});

    [[nodiscard]] static std::shared_ptr<bgl::scene::SceneNode>
    FindNodeByName(const std::shared_ptr<bgl::scene::SceneNode>& root, std::string_view name);

    /**
     * @brief Clears all cached prefabs.
     */
    [[nodiscard]] bgl::scene::PrefabLibrary& Library() noexcept { return library_; }
    [[nodiscard]] const bgl::scene::PrefabLibrary& Library() const noexcept { return library_; }

    void Clear() noexcept;

private:
    void CollectSmokeAnchors(const std::shared_ptr<bgl::scene::SceneNode>& node, const glm::mat4& parentWorld,
                             std::vector<glm::vec3>& outAnchors);

    std::shared_ptr<bgl::scene::SceneNode>
    CloneNodeSubtree(const PrefabEntry& entry, const std::shared_ptr<bgl::scene::SceneNode>& srcNode,
                     bgl::scene::Scene& targetScene, std::unordered_map<int, int>& sourceToTargetNodeIndex,
                     std::vector<int>& outClonedNodeIndices,
                     std::vector<std::shared_ptr<bgl::scene::SceneNode>>& outSkinnedNodes);

    bgl::scene::FastGltfLoader loader_;
    std::unordered_map<std::string, PrefabEntry> prefabs_{};
    bgl::scene::PrefabLibrary library_;
    std::unordered_map<std::string, PrefabEntry> entries_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_PREFABREGISTRY_HPP
