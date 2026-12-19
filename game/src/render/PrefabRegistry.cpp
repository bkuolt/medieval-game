/**
 * @file PrefabRegistry.cpp
 * @brief Implementation of multi-GLB prefab loading, material remapping, and independent skeletal instancing.
 */
#include "render/PrefabRegistry.hpp"
#include "core/Log.hpp"
#include <algorithm>
#include <cmath>
#include <format>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace medieval::render {

namespace {

void OffsetTextureIndex(int& index, int offset) noexcept {
    if (index >= 0) {
        index += offset;
    }
}

void RemapMaterialTextureIndices(bgl::scene::Material& mat, int imageOffset) noexcept {
    OffsetTextureIndex(mat.baseColorTextureIndex, imageOffset);
    OffsetTextureIndex(mat.metallicRoughnessTextureIndex, imageOffset);
    OffsetTextureIndex(mat.normalTextureIndex, imageOffset);
    OffsetTextureIndex(mat.occlusionTextureIndex, imageOffset);
    OffsetTextureIndex(mat.emissiveTextureIndex, imageOffset);
    OffsetTextureIndex(mat.clearcoatTextureIndex, imageOffset);
    OffsetTextureIndex(mat.transmissionTextureIndex, imageOffset);
    OffsetTextureIndex(mat.sheenColorTextureIndex, imageOffset);
    OffsetTextureIndex(mat.specularTextureIndex, imageOffset);
    OffsetTextureIndex(mat.thicknessTextureIndex, imageOffset);
}

} // namespace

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

PrefabRegistry::PrefabRegistry(bgl::scene::AssetManager& assetManager) : loader_(assetManager) {}

bgl::core::Result<void> PrefabRegistry::LoadPrefab(std::string_view id, std::string_view relativePath) {
    const std::string key{id};
    if (prefabs_.contains(key)) {
        return {};
    }

    const std::string resolved{ResolveAssetPath(relativePath)};
    if (!std::filesystem::exists(resolved)) {
        return std::unexpected(std::format("Prefab '{}' not found at '{}'", id, resolved));
    }

    auto loaded{loader_.LoadFromFile(resolved)};
    if (!loaded) {
        return std::unexpected(std::format("Failed to load prefab '{}' ({}): {}", id, resolved, loaded.error()));
    }

    PrefabEntry entry{};
    entry.id = key;
    entry.resolvedPath = resolved;
    entry.sourceScene = std::move(*loaded);
    entry.sourceScene->Update();

    for (const auto& root : entry.sourceScene->rootNodes) {
        CollectSmokeAnchors(root, glm::mat4{1.0f}, entry.smokeAnchorLocals);
    }

    BGL_LOG_INFO("Loaded prefab '{}' from '{}' ({} meshes, {} materials, {} images, {} skins, {} anims, {} smoke anchors)",
                 entry.id, entry.resolvedPath, entry.sourceScene->meshes.size(), entry.sourceScene->materials.size(),
                 entry.sourceScene->cpuImages.size(), entry.sourceScene->skins.size(),
                 entry.sourceScene->animations.size(), entry.smokeAnchorLocals.size());

    prefabs_.emplace(key, std::move(entry));
    return {};
}

bool PrefabRegistry::HasPrefab(std::string_view id) const noexcept {
    return prefabs_.contains(std::string{id});
}

const PrefabEntry* PrefabRegistry::FindPrefab(std::string_view id) const noexcept {
    const auto it{prefabs_.find(std::string{id})};
    return (it != prefabs_.end()) ? &it->second : nullptr;
}

bgl::core::Result<void> PrefabRegistry::RegisterInScene(std::string_view id, bgl::scene::Scene& targetScene) {
    const auto it{prefabs_.find(std::string{id})};
    if (it == prefabs_.end()) {
        return std::unexpected(std::format("Prefab '{}' is not loaded", id));
    }

    PrefabEntry& entry{it->second};
    if (entry.registeredInTarget) {
        return {};
    }

    const auto& src{*entry.sourceScene};
    const int imageOffset{static_cast<int>(targetScene.cpuImages.size())};
    const int materialOffset{static_cast<int>(targetScene.materials.size())};

    // 1. Copy CPU images into target scene and resize gpuTextures per PipelineScene.cpp:517 contract.
    targetScene.cpuImages.reserve(targetScene.cpuImages.size() + src.cpuImages.size());
    for (const auto& img : src.cpuImages) {
        targetScene.cpuImages.push_back(img);
    }
    targetScene.gpuTextures.resize(targetScene.cpuImages.size());

    // 2. Copy materials with remapped image indices.
    targetScene.materials.reserve(targetScene.materials.size() + src.materials.size());
    for (const auto& srcMat : src.materials) {
        bgl::scene::Material remapped{srcMat};
        RemapMaterialTextureIndices(remapped, imageOffset);
        targetScene.materials.push_back(std::move(remapped));
    }

    // 3. Create one shared registered Mesh per source Mesh with remapped material indices.
    entry.registeredMeshes.reserve(src.meshes.size());
    for (const auto& srcMesh : src.meshes) {
        if (!srcMesh) {
            continue;
        }
        auto meshCopy{std::make_shared<bgl::scene::Mesh>()};
        meshCopy->name = srcMesh->name;
        meshCopy->primitives.reserve(srcMesh->primitives.size());
        for (const auto& srcPrim : srcMesh->primitives) {
            bgl::scene::MeshPrimitive primCopy{srcPrim};
            if (primCopy.materialIndex >= 0) {
                primCopy.materialIndex += materialOffset;
            }
            meshCopy->primitives.push_back(std::move(primCopy));
        }
        targetScene.meshes.push_back(meshCopy);
        entry.registeredMeshes.push_back(meshCopy);
        entry.meshMap.emplace(srcMesh.get(), meshCopy);
    }

    entry.registeredInTarget = true;
    return {};
}

bgl::core::Result<InstantiatedPrefab> PrefabRegistry::InstantiatePrefab(std::string_view id,
                                                                        bgl::scene::Scene& targetScene,
                                                                        const glm::vec3& position, float rotYRad,
                                                                        float uniformScale,
                                                                        std::string_view instanceName) {
    if (auto regRes{RegisterInScene(id, targetScene)}; !regRes) {
        return std::unexpected(regRes.error());
    }

    const PrefabEntry& entry{prefabs_.at(std::string{id})};
    const auto& src{*entry.sourceScene};

    InstantiatedPrefab result{};

    auto wrapperRoot{std::make_shared<bgl::scene::SceneNode>()};
    wrapperRoot->name = instanceName.empty() ? std::string{id} : std::string{instanceName};
    wrapperRoot->translation = position;
    wrapperRoot->rotation = glm::angleAxis(rotYRad, glm::vec3{0.0f, 1.0f, 0.0f});
    wrapperRoot->scale = glm::vec3{uniformScale};
    wrapperRoot->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(wrapperRoot);
    result.clonedNodeIndices.push_back(wrapperRoot->nodeIndex);

    std::vector<std::shared_ptr<bgl::scene::SceneNode>> skinnedNodes{};
    for (const auto& srcRoot : src.rootNodes) {
        auto clonedChild{CloneNodeSubtree(entry, srcRoot, targetScene, result.sourceToTargetNodeIndex,
                                          result.clonedNodeIndices, skinnedNodes)};
        wrapperRoot->children.push_back(std::move(clonedChild));
    }

    // Clone skins independently so each animated character reads its own skeleton nodes in targetScene.allNodes.
    if (!src.skins.empty() && !skinnedNodes.empty()) {
        std::unordered_map<int, int> skinMap{};
        for (const auto& node : skinnedNodes) {
            const int srcSkinIdx{node->skinIndex};
            if (srcSkinIdx < 0 || static_cast<size_t>(srcSkinIdx) >= src.skins.size()) {
                node->skinIndex = -1;
                continue;
            }
            if (auto found{skinMap.find(srcSkinIdx)}; found != skinMap.end()) {
                node->skinIndex = found->second;
                continue;
            }

            const auto& srcSkin{src.skins[static_cast<size_t>(srcSkinIdx)]};
            bgl::scene::Skin skinCopy{};
            skinCopy.name = srcSkin.name;
            skinCopy.inverseBindMatrices = srcSkin.inverseBindMatrices;
            skinCopy.joints.reserve(srcSkin.joints.size());
            for (const int srcJointIdx : srcSkin.joints) {
                const auto jt{result.sourceToTargetNodeIndex.find(srcJointIdx)};
                skinCopy.joints.push_back((jt != result.sourceToTargetNodeIndex.end()) ? jt->second : -1);
            }
            if (srcSkin.skeletonRootNodeIndex >= 0) {
                const auto st{result.sourceToTargetNodeIndex.find(srcSkin.skeletonRootNodeIndex)};
                skinCopy.skeletonRootNodeIndex =
                    (st != result.sourceToTargetNodeIndex.end()) ? st->second : wrapperRoot->nodeIndex;
            } else {
                skinCopy.skeletonRootNodeIndex = wrapperRoot->nodeIndex;
            }

            const int newSkinIdx{static_cast<int>(targetScene.skins.size())};
            targetScene.skins.push_back(std::move(skinCopy));
            skinMap.emplace(srcSkinIdx, newSkinIdx);
            result.clonedSkinIndices.push_back(newSkinIdx);
            node->skinIndex = newSkinIdx;
        }
    }

    wrapperRoot->UpdateLocalTransform();
    wrapperRoot->UpdateTransforms(glm::mat4{1.0f});
    targetScene.rootNodes.push_back(wrapperRoot);
    result.rootNode = wrapperRoot;
    return result;
}

std::shared_ptr<bgl::scene::SceneNode>
PrefabRegistry::FindNodeByName(const std::shared_ptr<bgl::scene::SceneNode>& root, std::string_view name) {
    if (!root) {
        return nullptr;
    }
    if (root->name == name) {
        return root;
    }
    for (const auto& child : root->children) {
        if (auto hit{FindNodeByName(child, name)}) {
            return hit;
        }
    }
    return nullptr;
}

void PrefabRegistry::Clear() noexcept {
    prefabs_.clear();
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

std::shared_ptr<bgl::scene::SceneNode>
PrefabRegistry::CloneNodeSubtree(const PrefabEntry& entry, const std::shared_ptr<bgl::scene::SceneNode>& srcNode,
                                 bgl::scene::Scene& targetScene,
                                 std::unordered_map<int, int>& sourceToTargetNodeIndex,
                                 std::vector<int>& outClonedNodeIndices,
                                 std::vector<std::shared_ptr<bgl::scene::SceneNode>>& outSkinnedNodes) {
    auto dst{std::make_shared<bgl::scene::SceneNode>()};
    dst->name = srcNode->name;
    dst->translation = srcNode->translation;
    dst->rotation = srcNode->rotation;
    dst->scale = srcNode->scale;
    dst->morphWeights = srcNode->morphWeights;
    dst->localTransform = srcNode->localTransform;
    dst->worldTransform = srcNode->worldTransform;
    dst->worldAABB = srcNode->worldAABB;
    dst->skinIndex = srcNode->skinIndex;
    dst->nodeIndex = static_cast<int>(targetScene.allNodes.size());

    if (srcNode->mesh) {
        if (auto found{entry.meshMap.find(srcNode->mesh.get())}; found != entry.meshMap.end()) {
            dst->mesh = found->second;
        }
    }

    targetScene.allNodes.push_back(dst);
    outClonedNodeIndices.push_back(dst->nodeIndex);
    if (srcNode->nodeIndex >= 0) {
        sourceToTargetNodeIndex.emplace(srcNode->nodeIndex, dst->nodeIndex);
    }
    if (dst->skinIndex >= 0) {
        outSkinnedNodes.push_back(dst);
    }

    dst->children.reserve(srcNode->children.size());
    for (const auto& child : srcNode->children) {
        dst->children.push_back(CloneNodeSubtree(entry, child, targetScene, sourceToTargetNodeIndex,
                                                 outClonedNodeIndices, outSkinnedNodes));
    }

    return dst;
}

} // namespace medieval::render
