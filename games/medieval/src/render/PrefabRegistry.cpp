/**
 * @file PrefabRegistry.cpp
 * @brief Thin adapter delegating prefab caching, scene remapping, and instancing to bgl::scene::PrefabLibrary.
 */
#include "render/PrefabRegistry.hpp"
#include "core/Log.hpp"
#include <filesystem>
#include <glm/gtc/quaternion.hpp>

namespace medieval::render {

std::string ResolveAssetPath(std::string_view relativePath) {
    namespace fs = std::filesystem;
    const fs::path direct{relativePath};
    if (fs::exists(direct)) {
        return direct.string();
    }
    const fs::path parent{fs::path{".."} / direct};
    if (fs::exists(parent)) {
        return parent.string();
    }
    return std::string{relativePath};
}

PrefabRegistry::PrefabRegistry(bgl::scene::AssetManager& assetManager) : library_{assetManager} {}

bgl::core::Result<void> PrefabRegistry::LoadPrefab(std::string_view id, std::string_view relativePath) {
    const std::string key{id};
    if (entries_.contains(key)) {
        return {};
    }

    const std::string resolved{ResolveAssetPath(relativePath)};
    if (auto res{library_.Load(key, resolved)}; !res) {
        return res;
    }

    const bgl::scene::PrefabEntry* base{library_.Find(key)};
    PrefabEntry entry{.base = base};
    if (base && base->sourceScene) {
        for (const auto& root : base->sourceScene->rootNodes) {
            CollectSmokeAnchors(root, glm::mat4{1.0f}, entry.smokeAnchorLocals);
        }
        BGL_LOG_INFO("Loaded prefab '{}' from '{}' ({} meshes, {} mats, {} skins, {} anims)", key, resolved,
                     base->sourceScene->meshes.size(), base->sourceScene->materials.size(),
                     base->sourceScene->skins.size(), base->sourceScene->animations.size());
    }
    entries_.emplace(key, std::move(entry));
    return {};
}

bool PrefabRegistry::HasPrefab(std::string_view id) const noexcept {
    return library_.Has(id);
}

const PrefabEntry* PrefabRegistry::FindPrefab(std::string_view id) const noexcept {
    const auto it{entries_.find(std::string{id})};
    return (it != entries_.end()) ? &it->second : nullptr;
}

bgl::core::Result<void> PrefabRegistry::RegisterInScene(std::string_view id, bgl::scene::Scene& targetScene) {
    return library_.RegisterInScene(id, targetScene);
}

bgl::core::Result<InstantiatedPrefab>
PrefabRegistry::InstantiatePrefab(std::string_view id, bgl::scene::Scene& targetScene, const glm::vec3& position,
                                  float rotYRad, float uniformScale, std::string_view instanceName) {
    return library_.Instantiate(id, targetScene,
                                {
                                    .position = position,
                                    .rotation = glm::angleAxis(rotYRad, glm::vec3{0.0f, 1.0f, 0.0f}),
                                    .scale = glm::vec3{uniformScale},
                                    .instanceName = instanceName,
                                });
}

bgl::core::Result<std::vector<std::shared_ptr<bgl::scene::SceneNode>>>
PrefabRegistry::InstantiateClustered(std::string_view id, bgl::scene::Scene& targetScene,
                                     std::span<const bgl::scene::ClusterInstance> instances,
                                     const bgl::scene::ClusterOptions& opts) {
    return library_.InstantiateClustered(id, targetScene, instances, opts);
}

std::shared_ptr<bgl::scene::SceneNode>
PrefabRegistry::FindNodeByName(const std::shared_ptr<bgl::scene::SceneNode>& root, std::string_view name) {
    return bgl::scene::SceneNode::FindByName(root, name);
}

void PrefabRegistry::Clear() noexcept {
    entries_.clear();
    library_.Clear();
}

void PrefabRegistry::CollectSmokeAnchors(const std::shared_ptr<bgl::scene::SceneNode>& node,
                                         const glm::mat4& parentWorld, std::vector<glm::vec3>& outAnchors) {
    if (!node) {
        return;
    }
    const glm::mat4 world{parentWorld * node->localTransform};
    if (node->name.starts_with("SmokeAnchor")) {
        outAnchors.push_back(glm::vec3{world[3]});
    }
    for (const auto& child : node->children) {
        CollectSmokeAnchors(child, world, outAnchors);
    }
}

} // namespace medieval::render
