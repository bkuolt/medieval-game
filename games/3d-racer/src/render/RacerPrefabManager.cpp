/**
 * @file RacerPrefabManager.cpp
 * @brief glTF prefab loading, material/mesh remapping, and partial per-frame car node transform updates.
 */
#include "render/RacerPrefabManager.hpp"
#include "core/Log.hpp"
#include "render/BeachTerrainHeight.hpp"
#include "render/RacerPaths.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <glm/gtc/matrix_transform.hpp>
#include <map>

namespace racer::render {

namespace {

void OffsetTexIdx(int& index, int offset) noexcept {
    if (index >= 0) {
        index += offset;
    }
}

void RemapMaterial(bgl::scene::Material& mat, int imageOffset) noexcept {
    OffsetTexIdx(mat.baseColorTextureIndex, imageOffset);
    OffsetTexIdx(mat.metallicRoughnessTextureIndex, imageOffset);
    OffsetTexIdx(mat.normalTextureIndex, imageOffset);
    OffsetTexIdx(mat.occlusionTextureIndex, imageOffset);
    OffsetTexIdx(mat.emissiveTextureIndex, imageOffset);
    OffsetTexIdx(mat.clearcoatTextureIndex, imageOffset);
    OffsetTexIdx(mat.transmissionTextureIndex, imageOffset);
    OffsetTexIdx(mat.sheenColorTextureIndex, imageOffset);
    OffsetTexIdx(mat.specularTextureIndex, imageOffset);
    OffsetTexIdx(mat.thicknessTextureIndex, imageOffset);
}

} // namespace

RacerPrefabManager::RacerPrefabManager(bgl::scene::AssetManager& assetManager) : loader_(assetManager) {}

bgl::core::Result<void> RacerPrefabManager::LoadPrefab(std::string_view id, std::string_view relativePath) {
    const std::string key{id};
    if (prefabs_.contains(key)) {
        return {};
    }
    const std::string resolved{ResolveGamePath(relativePath)};
    if (!std::filesystem::exists(resolved)) {
        return std::unexpected(std::format("Racer prefab '{}' not found at '{}'", id, resolved));
    }
    auto loaded{loader_.LoadFromFile(resolved)};
    if (!loaded) {
        return std::unexpected(std::format("Failed loading prefab '{}' ({}): {}", id, resolved, loaded.error()));
    }
    PrefabData data{};
    data.resolvedPath = resolved;
    data.sourceScene = std::move(*loaded);
    data.sourceScene->Update();

    BGL_LOG_INFO("Loaded racer prefab '{}' from '{}' ({} meshes, {} materials)", key, resolved,
                 data.sourceScene->meshes.size(), data.sourceScene->materials.size());
    prefabs_.emplace(key, std::move(data));
    return {};
}

bool RacerPrefabManager::HasPrefab(std::string_view id) const noexcept {
    return prefabs_.contains(std::string{id});
}

bgl::core::Result<void> RacerPrefabManager::RegisterInScene(std::string_view id, bgl::scene::Scene& targetScene) {
    const auto it{prefabs_.find(std::string{id})};
    if (it == prefabs_.end()) {
        return std::unexpected(std::format("Prefab '{}' is not loaded", id));
    }
    PrefabData& data{it->second};
    if (data.registered) {
        return {};
    }

    const auto& src{*data.sourceScene};
    const int imageOffset{static_cast<int>(targetScene.cpuImages.size())};
    const int materialOffset{static_cast<int>(targetScene.materials.size())};

    targetScene.cpuImages.insert(targetScene.cpuImages.end(), src.cpuImages.begin(), src.cpuImages.end());
    targetScene.gpuTextures.resize(targetScene.cpuImages.size());

    targetScene.materials.reserve(targetScene.materials.size() + src.materials.size());
    for (const auto& srcMat : src.materials) {
        bgl::scene::Material matCopy{srcMat};
        RemapMaterial(matCopy, imageOffset);
        targetScene.materials.push_back(std::move(matCopy));
    }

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
        data.meshMap.emplace(srcMesh.get(), meshCopy);
    }

    data.registered = true;
    return {};
}

std::shared_ptr<bgl::scene::SceneNode>
RacerPrefabManager::CloneSubtree(const PrefabData& data, const std::shared_ptr<bgl::scene::SceneNode>& srcNode,
                                 bgl::scene::Scene& targetScene, bool markDynamic) {
    auto copy{std::make_shared<bgl::scene::SceneNode>()};
    copy->name = srcNode->name;
    copy->translation = srcNode->translation;
    copy->rotation = srcNode->rotation;
    copy->scale = srcNode->scale;
    copy->isDynamic = markDynamic;
    copy->castsShadow = srcNode->castsShadow;
    copy->canOcclude = !markDynamic && srcNode->canOcclude;
    copy->maxRenderDistance = srcNode->maxRenderDistance;
    copy->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(copy);

    if (srcNode->mesh) {
        if (const auto mit{data.meshMap.find(srcNode->mesh.get())}; mit != data.meshMap.end()) {
            copy->mesh = mit->second;
        }
    }

    copy->children.reserve(srcNode->children.size());
    for (const auto& ch : srcNode->children) {
        copy->children.push_back(CloneSubtree(data, ch, targetScene, markDynamic));
    }
    copy->UpdateLocalTransform();
    return copy;
}

std::shared_ptr<bgl::scene::SceneNode> RacerPrefabManager::FindNode(const std::shared_ptr<bgl::scene::SceneNode>& root,
                                                                    std::string_view name) {
    if (!root) {
        return nullptr;
    }
    if (root->name == name) {
        return root;
    }
    for (const auto& ch : root->children) {
        if (auto hit{FindNode(ch, name)}) {
            return hit;
        }
    }
    return nullptr;
}

bgl::core::Result<CarVisualRig> RacerPrefabManager::SpawnPlayerCar(std::string_view prefabId,
                                                                   bgl::scene::Scene& targetScene) {
    if (auto r{RegisterInScene(prefabId, targetScene)}; !r) {
        return std::unexpected(r.error());
    }
    const PrefabData& data{prefabs_.at(std::string{prefabId})};

    CarVisualRig rig{};
    auto wrapper{std::make_shared<bgl::scene::SceneNode>()};
    wrapper->name = "PlayerCarWrapper";
    wrapper->isDynamic = true;
    wrapper->canOcclude = false;
    wrapper->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(wrapper);

    for (const auto& srcRoot : data.sourceScene->rootNodes) {
        wrapper->children.push_back(CloneSubtree(data, srcRoot, targetScene, true));
    }
    wrapper->UpdateLocalTransform();
    wrapper->UpdateTransforms(glm::mat4{1.0f});
    targetScene.rootNodes.push_back(wrapper);

    rig.wrapperRoot = wrapper;
    rig.wheelFL = FindNode(wrapper, "Wheel_FL");
    rig.wheelFR = FindNode(wrapper, "Wheel_FR");
    rig.wheelRL = FindNode(wrapper, "Wheel_RL");
    rig.wheelRR = FindNode(wrapper, "Wheel_RR");
    rig.exhaustL = FindNode(wrapper, "Socket_Exhaust_L");
    rig.exhaustR = FindNode(wrapper, "Socket_Exhaust_R");
    rig.smokeRL = FindNode(wrapper, "Socket_Smoke_RL");
    rig.smokeRR = FindNode(wrapper, "Socket_Smoke_RR");

    if (rig.wheelFL)
        rig.wheelBaseRot[0] = rig.wheelFL->rotation;
    if (rig.wheelFR)
        rig.wheelBaseRot[1] = rig.wheelFR->rotation;
    if (rig.wheelRL)
        rig.wheelBaseRot[2] = rig.wheelRL->rotation;
    if (rig.wheelRR)
        rig.wheelBaseRot[3] = rig.wheelRR->rotation;

    return rig;
}

void RacerPrefabManager::SyncCarPose(bgl::scene::Scene& targetScene, CarVisualRig& rig, const glm::vec3& pos,
                                     const glm::quat& rot, const std::array<float, 4>& wheelSpinRad,
                                     float frontSteerRad) noexcept {
    if (!rig.wrapperRoot) {
        return;
    }
    rig.wrapperRoot->translation = pos;
    rig.wrapperRoot->rotation = rot;
    rig.wrapperRoot->UpdateLocalTransform();

    auto updateWheel = [](const std::shared_ptr<bgl::scene::SceneNode>& node, const glm::quat& baseRot, float spinRad,
                          float steerRad) {
        if (!node) {
            return;
        }
        const glm::quat qSteer{glm::angleAxis(steerRad, glm::vec3{0.0f, 1.0f, 0.0f})};
        const glm::quat qSpin{glm::angleAxis(-spinRad, glm::vec3{1.0f, 0.0f, 0.0f})};
        node->rotation = glm::normalize(baseRot * qSteer * qSpin);
        node->UpdateLocalTransform();
    };

    updateWheel(rig.wheelFL, rig.wheelBaseRot[0], wheelSpinRad[0], frontSteerRad);
    updateWheel(rig.wheelFR, rig.wheelBaseRot[1], wheelSpinRad[1], frontSteerRad);
    updateWheel(rig.wheelRL, rig.wheelBaseRot[2], wheelSpinRad[2], 0.0f);
    updateWheel(rig.wheelRR, rig.wheelBaseRot[3], wheelSpinRad[3], 0.0f);

    rig.wrapperRoot->UpdateTransforms(glm::mat4{1.0f});
    ++targetScene.transformVersion_;
}

void RacerPrefabManager::ResetSceneRegistrations() noexcept {
    for (auto& [id, data] : prefabs_) {
        data.registered = false;
        data.meshMap.clear();
    }
}

void RacerPrefabManager::Clear() noexcept {
    prefabs_.clear();
}

bgl::core::Result<void> RacerPrefabManager::SpawnStaticLandmark(std::string_view prefabId,
                                                                bgl::scene::Scene& targetScene,
                                                                const glm::vec3& worldPos, float yawRad, float scale,
                                                                float maxRenderDistance) {
    if (auto r{RegisterInScene(prefabId, targetScene)}; !r) {
        return r;
    }
    const PrefabData& data{prefabs_.at(std::string{prefabId})};
    auto wrapper{std::make_shared<bgl::scene::SceneNode>()};
    wrapper->name = std::format("Landmark_{}", prefabId);
    wrapper->translation = worldPos;
    wrapper->rotation = glm::angleAxis(yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    wrapper->scale = glm::vec3{scale};
    wrapper->isDynamic = false;
    wrapper->canOcclude = false;
    wrapper->castsShadow = true;
    wrapper->maxRenderDistance = maxRenderDistance;
    wrapper->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(wrapper);

    for (const auto& srcRoot : data.sourceScene->rootNodes) {
        auto child{CloneSubtree(data, srcRoot, targetScene, false)};
        child->canOcclude = false;
        child->maxRenderDistance = maxRenderDistance;
        wrapper->children.push_back(std::move(child));
    }
    wrapper->UpdateLocalTransform();
    wrapper->UpdateTransforms(glm::mat4{1.0f});
    targetScene.rootNodes.push_back(std::move(wrapper));
    return {};
}

bgl::core::Result<void> RacerPrefabManager::SpawnInstancedProps(std::string_view prefabId,
                                                                bgl::scene::Scene& targetScene,
                                                                std::span<const PropInstance> instances,
                                                                float maxRenderDistance, bool castsShadow) {
    if (instances.empty()) {
        return {};
    }
    if (auto r{RegisterInScene(prefabId, targetScene)}; !r) {
        return r;
    }
    const PrefabData& data{prefabs_.at(std::string{prefabId})};

    // Group into ~150 m spatial clusters for effective frustum/distance culling while keeping draw calls low
    constexpr float kClusterSize{150.0f};
    std::map<std::pair<int, int>, std::vector<PropInstance>> clusters{};
    for (const auto& inst : instances) {
        const int cx{static_cast<int>(std::floor(inst.position.x / kClusterSize))};
        const int cz{static_cast<int>(std::floor(inst.position.z / kClusterSize))};
        clusters[{cx, cz}].push_back(inst);
    }

    auto attachInstances = [](const auto& self, const std::shared_ptr<bgl::scene::SceneNode>& node,
                              const std::vector<glm::mat4>& xforms, const std::vector<glm::vec4>& customData,
                              float maxDist, bool shadow) -> void {
        node->canOcclude = false;
        node->castsShadow = shadow;
        node->maxRenderDistance = maxDist;
        if (node->mesh) {
            node->instanceTransforms = xforms;
            node->instanceCustomData = customData;
        }
        for (const auto& ch : node->children) {
            self(self, ch, xforms, customData, maxDist, shadow);
        }
    };

    for (const auto& [cell, bucket] : clusters) {
        std::vector<glm::mat4> xforms{};
        std::vector<glm::vec4> customData{};
        xforms.reserve(bucket.size());
        customData.reserve(bucket.size());
        for (const auto& inst : bucket) {
            glm::mat4 m{1.0f};
            m = glm::translate(m, inst.position);
            m = glm::rotate(m, inst.yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
            m = glm::scale(m, glm::vec3{inst.scale});
            xforms.push_back(m);
            customData.push_back(glm::vec4{inst.tint, inst.windPhase});
        }

        auto wrapper{std::make_shared<bgl::scene::SceneNode>()};
        wrapper->name = std::format("Props_{}_{}_{}", prefabId, cell.first, cell.second);
        wrapper->isDynamic = false;
        wrapper->canOcclude = false;
        wrapper->castsShadow = castsShadow;
        wrapper->maxRenderDistance = maxRenderDistance;
        wrapper->nodeIndex = static_cast<int>(targetScene.allNodes.size());
        targetScene.allNodes.push_back(wrapper);

        for (const auto& srcRoot : data.sourceScene->rootNodes) {
            auto ch{CloneSubtree(data, srcRoot, targetScene, false)};
            attachInstances(attachInstances, ch, xforms, customData, maxRenderDistance, castsShadow);
            wrapper->children.push_back(std::move(ch));
        }
        wrapper->UpdateLocalTransform();
        wrapper->UpdateTransforms(glm::mat4{1.0f});
        targetScene.rootNodes.push_back(std::move(wrapper));
    }
    return {};
}

void RacerPrefabManager::PopulateTrackScenery(const sim::TrackDef& trackDef, const sim::TrackSpline& track,
                                              bgl::scene::Scene& targetScene) {
    if (!track.IsBuilt()) {
        return;
    }

    auto resolvePrefabId = [this, &trackDef](const std::string& prefabFile) -> std::string {
        const std::string stem{std::filesystem::path{prefabFile}.stem().string()};
        if (!HasPrefab(stem)) {
            const std::string rel{std::format("assets/models/{}/{}", trackDef.theme.biome, prefabFile)};
            if (auto r{LoadPrefab(stem, rel)}; !r) {
                BGL_LOG_WARN("Skipping scenery prefab '{}': {}", prefabFile, r.error());
                return {};
            }
        }
        return stem;
    };

    // 1. Landmarks
    for (const auto& lm : trackDef.landmarks) {
        const std::string id{resolvePrefabId(lm.prefab)};
        if (id.empty()) {
            continue;
        }
        glm::vec3 pos{lm.pos};
        float yawRad{glm::radians(lm.yawDeg)};
        if (lm.alignToTrack) {
            const sim::TrackSample smp{track.EvaluateAtS(track.WrapS(lm.s))};
            pos = smp.pos + smp.right * lm.d;
            yawRad = std::atan2(smp.tangent.x, -smp.tangent.z) + glm::radians(lm.yawDeg);
        }
        if (auto r{SpawnStaticLandmark(id, targetScene, pos, yawRad, lm.scale, 0.0f)}; !r) {
            BGL_LOG_WARN("Failed spawning landmark '{}': {}", lm.prefab, r.error());
        }
    }

    // 2. Deterministic prop zones
    uint32_t rngState{0xC0A57101u};
    auto nextFloat01 = [&rngState]() noexcept -> float {
        rngState += 0x9E3779B9u;
        uint32_t z{rngState};
        z = (z ^ (z >> 16u)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13u)) * 0xC2B2AE35u;
        z = z ^ (z >> 16u);
        return static_cast<float>(z & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    };

    std::unordered_map<std::string, std::vector<PropInstance>> batches{};
    const float totalLen{track.GetTotalLength()};

    for (const auto& zone : trackDef.propZones) {
        if (zone.prefabs.empty() || zone.spacingM <= 0.5f) {
            continue;
        }
        const float sMaxClamped{std::min(zone.sMax, totalLen)};
        for (float s{std::max(0.0f, zone.sMin)}; s < sMaxClamped; s += zone.spacingM) {
            const sim::TrackSample smp{track.EvaluateAtS(track.WrapS(s))};
            const float halfW{smp.width * 0.5f};

            auto emitOnSide = [&](float sideSign, bool isChevron) {
                const size_t pIdx{static_cast<size_t>(nextFloat01() * static_cast<float>(zone.prefabs.size())) %
                                  zone.prefabs.size()};
                const std::string& prefabFile{zone.prefabs[pIdx]};
                const std::string id{resolvePrefabId(prefabFile)};
                if (id.empty()) {
                    return;
                }

                const float dOff{halfW + glm::mix(zone.dOffsetMin, zone.dOffsetMax, nextFloat01())};
                glm::vec3 pos{smp.pos + smp.right * (sideSign * dOff)};
                if (isChevron || id == "streetlamp") {
                    pos.y = smp.pos.y;
                } else {
                    const float groundY{EvaluateCoastalTerrainHeight(pos.x, pos.z, track)};
                    if (groundY < 0.18f && id != "rock_islet") {
                        return; // Keep beach furniture out of deep ocean
                    }
                    pos.y = groundY - 0.08f;
                }

                const float trackYaw{std::atan2(smp.tangent.x, -smp.tangent.z)};
                float yawRad{trackYaw};
                if (isChevron) {
                    // Face slightly inward toward oncoming player
                    yawRad = trackYaw + (sideSign * 0.18f);
                } else if (id == "streetlamp") {
                    // Arm extends inward over road
                    yawRad = trackYaw + ((sideSign < 0.0f) ? 0.0f : 3.14159265f);
                } else {
                    yawRad = nextFloat01() * 6.2831853f;
                }

                const float scale{(isChevron || id == "streetlamp") ? 1.0f : glm::mix(0.85f, 1.22f, nextFloat01())};
                const float tintJitter{glm::mix(0.92f, 1.08f, nextFloat01())};
                batches[id].push_back(PropInstance{
                    .position = pos,
                    .yawRad = yawRad,
                    .scale = scale,
                    .tint = glm::vec3{tintJitter},
                    .windPhase = nextFloat01() * 6.2831853f,
                });
            };

            if (zone.side == "outerCurve") {
                if (std::abs(smp.curvature) >= zone.curvatureThreshold) {
                    const float outerSign{(smp.curvature > 0.0f) ? -1.0f : 1.0f};
                    emitOnSide(outerSign, true);
                }
            } else if (zone.side == "left") {
                emitOnSide(-1.0f, false);
            } else if (zone.side == "right") {
                emitOnSide(1.0f, false);
            } else {
                emitOnSide(-1.0f, false);
                emitOnSide(1.0f, false);
            }
        }
    }

    for (const auto& [id, list] : batches) {
        const bool smallProp{(id == "lounger" || id == "shrub_flower" || id == "umbrella_a" || id == "umbrella_b")};
        const float maxDist{smallProp ? 280.0f : 0.0f};
        const bool shadow{(id != "shrub_flower")};
        if (auto r{SpawnInstancedProps(id, targetScene, list, maxDist, shadow)}; !r) {
            BGL_LOG_WARN("Failed spawning instanced prop '{}': {}", id, r.error());
        }
    }
    BGL_LOG_INFO("Populated Coral Coast scenery: {} landmarks, {} instanced prop types.", trackDef.landmarks.size(),
                 batches.size());
}

} // namespace racer::render
