.
/**
 * @file PrefabLibrary.cpp
 * @brief Implementation of bgl::scene::PrefabLibrary multi-GLB loading, remapping, skin cloning, and clustering.
 */
#include "scene/PrefabLibrary.hpp"
#include "core/Log.hpp"
#include "core/NetworkFetcher.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <glm/gtc/matrix_transform.hpp>
#include <map>

namespace bgl::scene {

namespace {

void OffsetTextureIndex(int& index, int offset) noexcept {
    if (index >= 0) {
        index += offset;
    }
}

void RemapMaterialTextureIndices(Material& mat, int imageOffset) noexcept {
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

[[nodiscard]] glm::vec4 ComputeDeterministicTintAndPhase(const glm::vec3& pos) noexcept {
    const float s1{std::sin(pos.x * 12.9898f + pos.z * 78.233f) * 43758.5453f};
    const float s2{std::sin(pos.x * 39.346f - pos.z * 11.135f) * 24634.6345f};
    const float h1{s1 - std::floor(s1)};
    const float h2{s2 - std::floor(s2)};
    return glm::vec4{0.88f + h1 * 0.24f, 0.90f + h2 * 0.20f, 0.86f + (1.0f - h1) * 0.18f, h1 * 6.283185f};
}

void AttachClusterTransforms(const std::shared_ptr<SceneNode>& node, const std::vector<glm::mat4>& transforms,
                             const std::vector<glm::vec4>& customData, float maxDist, bool castsShadow) {
    if (!node) {
        return;
    }
    node->isDynamic = false;
    node->canOcclude = false;
    node->castsShadow = castsShadow;
    node->maxRenderDistance = maxDist;
    if (!node->GetPrimitives().empty()) {
        node->instanceTransforms = transforms;
        node->instanceCustomData = customData;
    }
    for (const auto& ch : node->children) {
        AttachClusterTransforms(ch, transforms, customData, maxDist, castsShadow);
    }
}

} // namespace

PrefabLibrary::PrefabLibrary(AssetManager& assetManager) : loader_(assetManager) {}

core::Result<void> PrefabLibrary::Load(std::string_view id, std::string_view uriOrPath) {
    const std::string key{id};
    if (prefabs_.contains(key)) {
        return {};
    }

    const bool hasScheme{uriOrPath.find("://") != std::string_view::npos || core::NetworkFetcher::IsDataUri(uriOrPath)};
    core::Result<std::shared_ptr<Scene>> loaded{std::unexpected("Uninitialized")};
    std::string resolvedLabel{uriOrPath};

    if (hasScheme) {
        auto bytes{core::NetworkFetcher::FetchSync(uriOrPath)};
        if (!bytes) {
            return std::unexpected(std::format("Failed to fetch prefab '{}' ({}): {}", id, uriOrPath, bytes.error()));
        }
        loaded = loader_.LoadFromMemory(*bytes, uriOrPath);
    } else {
        std::error_code ec{};
        if (!std::filesystem::exists(std::filesystem::path{uriOrPath}, ec) || ec) {
            return std::unexpected(std::format("Prefab '{}' not found at '{}'", id, uriOrPath));
        }
        loaded = loader_.LoadFromFile(std::string{uriOrPath});
    }

    if (!loaded || !(*loaded)) {
        return std::unexpected(std::format("Failed to load prefab '{}' ({}): {}", id, uriOrPath,
                                           loaded ? "empty scene" : loaded.error()));
    }

    return RegisterSourceScene(id, std::move(*loaded), resolvedLabel);
}

core::Result<void> PrefabLibrary::RegisterSourceScene(std::string_view id, std::shared_ptr<Scene> sourceScene,
                                                      std::string_view resolvedPath) {
    if (id.empty() || !sourceScene) {
        return std::unexpected("PrefabLibrary::RegisterSourceScene requires non-empty id and valid source scene");
    }
    const std::string key{id};
    sourceScene->Update();

    StoredPrefab stored{};
    stored.entry.id = key;
    stored.entry.resolvedPath = std::string{resolvedPath};
    stored.entry.sourceScene = std::move(sourceScene);

    BGL_LOG_INFO("Registered prefab '{}' ({} meshes, {} materials, {} images, {} skins, {} anims)", stored.entry.id,
                 stored.entry.sourceScene->meshes.size(), stored.entry.sourceScene->materials.size(),
                 stored.entry.sourceScene->cpuImages.size(), stored.entry.sourceScene->skins.size(),
                 stored.entry.sourceScene->animations.size());

    prefabs_.insert_or_assign(key, std::move(stored));
    return {};
}

bool PrefabLibrary::Has(std::string_view id) const noexcept {
    return prefabs_.contains(std::string{id});
}

const PrefabEntry* PrefabLibrary::Find(std::string_view id) const noexcept {
    const auto it{prefabs_.find(std::string{id})};
    return (it != prefabs_.end()) ? &it->second.entry : nullptr;
}

core::Result<void> PrefabLibrary::RegisterInScene(std::string_view id, Scene& targetScene) {
    const auto it{prefabs_.find(std::string{id})};
    if (it == prefabs_.end()) {
        return std::unexpected(std::format("Prefab '{}' is not loaded", id));
    }
    StoredPrefab& stored{it->second};
    if (stored.registrations.contains(&targetScene)) {
        return {};
    }

    const Scene& src{*stored.entry.sourceScene};
    const int imageOffset{static_cast<int>(targetScene.cpuImages.size())};
    const int materialOffset{static_cast<int>(targetScene.materials.size())};

    targetScene.cpuImages.reserve(targetScene.cpuImages.size() + src.cpuImages.size());
    for (const auto& img : src.cpuImages) {
        targetScene.cpuImages.push_back(img);
    }
    targetScene.gpuTextures.resize(targetScene.cpuImages.size());

    targetScene.materials.reserve(targetScene.materials.size() + src.materials.size());
    for (const auto& srcMat : src.materials) {
        Material matCopy{srcMat};
        RemapMaterialTextureIndices(matCopy, imageOffset);
        targetScene.materials.push_back(std::move(matCopy));
    }

    SceneRegistration reg{};
    reg.registeredMeshes.reserve(src.meshes.size());
    for (const auto& srcMesh : src.meshes) {
        if (!srcMesh) {
            continue;
        }
        auto meshCopy{std::make_shared<Mesh>()};
        meshCopy->name = srcMesh->name;
        meshCopy->primitives.reserve(srcMesh->primitives.size());
        for (const auto& srcPrim : srcMesh->primitives) {
            MeshPrimitive primCopy{srcPrim};
            if (primCopy.materialIndex >= 0) {
                primCopy.materialIndex += materialOffset;
            }
            meshCopy->primitives.push_back(std::move(primCopy));
        }
        targetScene.meshes.push_back(meshCopy);
        reg.registeredMeshes.push_back(meshCopy);
        reg.meshMap.emplace(srcMesh.get(), meshCopy);
    }

    stored.registrations.emplace(&targetScene, std::move(reg));
    return {};
}

std::shared_ptr<SceneNode> PrefabLibrary::CloneSubtree(const SceneRegistration& reg,
                                                       const std::shared_ptr<SceneNode>& srcNode, Scene& targetScene,
                                                       const InstantiateOptions& opts,
                                                       const std::unordered_map<int, int>* matRemap,
                                                       std::unordered_map<int, int>& sourceToTargetNodeIndex,
                                                       std::vector<int>& outClonedNodeIndices,
                                                       std::vector<std::shared_ptr<SceneNode>>& outSkinnedNodes) {
    auto copy{std::make_shared<SceneNode>()};
    copy->name = srcNode->name;
    copy->translation = srcNode->translation;
    copy->rotation = srcNode->rotation;
    copy->scale = srcNode->scale;
    copy->morphWeights = srcNode->morphWeights;
    copy->isDynamic = opts.isDynamic;
    copy->castsShadow = opts.castsShadow ? srcNode->castsShadow : false;
    copy->canOcclude = (!opts.isDynamic && opts.castsShadow && opts.canOcclude) ? srcNode->canOcclude : false;
    copy->maxRenderDistance = (opts.maxRenderDistance > 0.0f) ? opts.maxRenderDistance : srcNode->maxRenderDistance;
    copy->skinIndex = srcNode->skinIndex;
    copy->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(copy);
    outClonedNodeIndices.push_back(copy->nodeIndex);
    if (srcNode->nodeIndex >= 0) {
        sourceToTargetNodeIndex.emplace(srcNode->nodeIndex, copy->nodeIndex);
    }

    if (srcNode->mesh) {
        if (const auto mit{reg.meshMap.find(srcNode->mesh.get())}; mit != reg.meshMap.end()) {
            if (opts.overrideMaterialIndex >= 0) {
                auto overriddenMesh{std::make_shared<Mesh>()};
                overriddenMesh->name = mit->second->name + "_Override";
                overriddenMesh->primitives = mit->second->primitives;
                for (auto& prim : overriddenMesh->primitives) {
                    prim.materialIndex = opts.overrideMaterialIndex;
                }
                targetScene.meshes.push_back(overriddenMesh);
                copy->mesh = overriddenMesh;
            } else if (matRemap && !matRemap->empty()) {
                bool needsClone{false};
                for (const auto& prim : mit->second->primitives) {
                    if (matRemap->contains(prim.materialIndex)) {
                        needsClone = true;
                        break;
                    }
                }
                if (needsClone) {
                    auto clonedMesh{std::make_shared<Mesh>()};
                    clonedMesh->name = mit->second->name + "_Variant";
                    clonedMesh->primitives = mit->second->primitives;
                    for (auto& prim : clonedMesh->primitives) {
                        if (const auto rit{matRemap->find(prim.materialIndex)}; rit != matRemap->end()) {
                            prim.materialIndex = rit->second;
                        }
                    }
                    targetScene.meshes.push_back(clonedMesh);
                    copy->mesh = clonedMesh;
                } else {
                    copy->mesh = mit->second;
                }
            } else {
                copy->mesh = mit->second;
            }
        }
    }

    if (copy->skinIndex >= 0) {
        outSkinnedNodes.push_back(copy);
    }

    copy->children.reserve(srcNode->children.size());
    for (const auto& ch : srcNode->children) {
        if (!ch) {
            continue;
        }
        auto childCopy{CloneSubtree(reg, ch, targetScene, opts, matRemap, sourceToTargetNodeIndex, outClonedNodeIndices,
                                    outSkinnedNodes)};
        childCopy->parent = copy;
        copy->children.push_back(std::move(childCopy));
    }
    copy->UpdateLocalTransform();
    return copy;
}

core::Result<InstantiatedPrefab> PrefabLibrary::Instantiate(std::string_view id, Scene& targetScene,
                                                            const InstantiateOptions& opts) {
    if (auto regRes{RegisterInScene(id, targetScene)}; !regRes) {
        return std::unexpected(regRes.error());
    }

    const StoredPrefab& stored{prefabs_.at(std::string{id})};
    const Scene& src{*stored.entry.sourceScene};
    const SceneRegistration& reg{stored.registrations.at(&targetScene)};

    std::unordered_map<int, int> matRemap{};
    if (!opts.materialRules.empty() && opts.overrideMaterialIndex < 0) {
        for (const auto& [srcMeshPtr, targetMesh] : reg.meshMap) {
            (void)srcMeshPtr;
            for (const auto& prim : targetMesh->primitives) {
                const int matIdx{prim.materialIndex};
                if (matIdx < 0 || static_cast<size_t>(matIdx) >= targetScene.materials.size() ||
                    matRemap.contains(matIdx)) {
                    continue;
                }
                Material candidate{targetScene.materials[static_cast<size_t>(matIdx)]};
                bool mutated{false};
                for (const auto& rule : opts.materialRules) {
                    if (rule.predicate && rule.mutate && rule.predicate(candidate)) {
                        rule.mutate(candidate);
                        mutated = true;
                    }
                }
                if (mutated) {
                    const int newMatIdx{static_cast<int>(targetScene.materials.size())};
                    targetScene.materials.push_back(std::move(candidate));
                    matRemap.emplace(matIdx, newMatIdx);
                }
            }
        }
    }

    InstantiatedPrefab result{};
    auto wrapperRoot{std::make_shared<SceneNode>()};
    wrapperRoot->name = opts.instanceName.empty() ? std::string{id} : std::string{opts.instanceName};
    wrapperRoot->translation = opts.position;
    wrapperRoot->rotation = opts.rotation;
    wrapperRoot->scale = opts.scale;
    wrapperRoot->isDynamic = opts.isDynamic;
    wrapperRoot->castsShadow = opts.castsShadow;
    wrapperRoot->canOcclude = !opts.isDynamic && opts.castsShadow && opts.canOcclude;
    wrapperRoot->maxRenderDistance = opts.maxRenderDistance;
    wrapperRoot->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(wrapperRoot);
    result.clonedNodeIndices.push_back(wrapperRoot->nodeIndex);

    std::vector<std::shared_ptr<SceneNode>> skinnedNodes{};
    for (const auto& srcRoot : src.rootNodes) {
        if (!srcRoot) {
            continue;
        }
        auto childCopy{CloneSubtree(reg, srcRoot, targetScene, opts, &matRemap, result.sourceToTargetNodeIndex,
                                    result.clonedNodeIndices, skinnedNodes)};
        childCopy->parent = wrapperRoot;
        wrapperRoot->children.push_back(std::move(childCopy));
    }

    if (!src.skins.empty() && !skinnedNodes.empty()) {
        std::unordered_map<int, int> skinMap{};
        for (const auto& node : skinnedNodes) {
            const int srcSkinIdx{node->skinIndex};
            if (srcSkinIdx < 0 || static_cast<size_t>(srcSkinIdx) >= src.skins.size()) {
                node->skinIndex = -1;
                continue;
            }
            if (const auto found{skinMap.find(srcSkinIdx)}; found != skinMap.end()) {
                node->skinIndex = found->second;
                continue;
            }
            const auto& srcSkin{src.skins[static_cast<size_t>(srcSkinIdx)]};
            Skin skinCopy{};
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
    result.rootNode = std::move(wrapperRoot);
    return result;
}

core::Result<std::vector<std::shared_ptr<SceneNode>>>
PrefabLibrary::InstantiateClustered(std::string_view id, Scene& targetScene, std::span<const ClusterInstance> instances,
                                    const ClusterOptions& opts) {
    if (instances.empty()) {
        return std::vector<std::shared_ptr<SceneNode>>{};
    }
    if (auto regRes{RegisterInScene(id, targetScene)}; !regRes) {
        return std::unexpected(regRes.error());
    }

    struct CellKey {
        bool isInner{false};
        int x{0};
        int z{0};
        bool operator<(const CellKey& o) const noexcept {
            if (isInner != o.isInner) return isInner < o.isInner;
            if (x != o.x) return x < o.x;
            return z < o.z;
        }
    };

    const float outerCell{std::max(1.0f, opts.cellSizeM)};
    const float innerCell{std::max(1.0f, opts.innerCellSizeM)};
    std::map<CellKey, std::vector<ClusterInstance>> buckets{};
    for (const auto& inst : instances) {
        const bool isInner{(opts.innerRadiusM > 0.0f) && (std::abs(inst.position.x) <= opts.innerRadiusM) &&
                           (std::abs(inst.position.z) <= opts.innerRadiusM)};
        const float cellSize{isInner ? innerCell : outerCell};
        const CellKey key{
            .isInner = isInner,
            .x = static_cast<int>(std::floor(inst.position.x / cellSize)),
            .z = static_cast<int>(std::floor(inst.position.z / cellSize)),
        };
        buckets[key].push_back(inst);
    }

    std::vector<std::shared_ptr<SceneNode>> createdRoots{};
    createdRoots.reserve(buckets.size());
    for (const auto& [key, bucket] : buckets) {
        std::vector<glm::mat4> xforms{};
        std::vector<glm::vec4> customData{};
        xforms.reserve(bucket.size());
        customData.reserve(bucket.size());
        for (const auto& inst : bucket) {
            glm::mat4 m{1.0f};
            m = glm::translate(m, inst.position);
            m = glm::rotate(m, inst.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
            if (std::abs(inst.eulerTiltRad.x) > 1e-4f) {
                m = glm::rotate(m, inst.eulerTiltRad.x, glm::vec3{1.0f, 0.0f, 0.0f});
            }
            if (std::abs(inst.eulerTiltRad.z) > 1e-4f) {
                m = glm::rotate(m, inst.eulerTiltRad.z, glm::vec3{0.0f, 0.0f, 1.0f});
            }
            m = glm::scale(m, glm::vec3{inst.scale});
            xforms.push_back(m);
            customData.push_back(opts.generateTintAndWindPhase ? ComputeDeterministicTintAndPhase(inst.position)
                                                               : inst.customData);
        }

        const std::string name{std::format("{}_{}_{}_{}_{}", opts.namePrefix, id, key.isInner ? "i" : "o", key.x, key.z)};
        InstantiateOptions instOpts{};
        instOpts.instanceName = name;
        instOpts.isDynamic = false;
        instOpts.castsShadow = opts.castsShadow;
        instOpts.canOcclude = false;
        instOpts.maxRenderDistance = opts.maxRenderDistance;
        auto instRes{Instantiate(id, targetScene, instOpts)};
        if (!instRes) {
            return std::unexpected(instRes.error());
        }
        AttachClusterTransforms(instRes->rootNode, xforms, customData, opts.maxRenderDistance, opts.castsShadow);
        instRes->rootNode->UpdateTransforms(glm::mat4{1.0f});
        createdRoots.push_back(std::move(instRes->rootNode));
    }

    return createdRoots;
}

void PrefabLibrary::ResetRegistrations() noexcept {
    for (auto& [id, stored] : prefabs_) {
        (void)id;
        stored.registrations.clear();
    }
}

void PrefabLibrary::Clear() noexcept {
    prefabs_.clear();
}

} // namespace bgl::scene
