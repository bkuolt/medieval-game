/**
 * @file RacerPrefabManager.cpp
 * @brief glTF prefab loading, decoupled chassis/wheel rig syncing, AI/ghost car spawning, and multi-biome scenery.
 */
#include "render/RacerPrefabManager.hpp"
#include "core/Log.hpp"
#include "render/BiomeTerrainHeight.hpp"
#include "render/RacerPaths.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <map>

namespace racer::render {

namespace {

void OffsetTexIdx(int& index, int offset) noexcept {
    if (index >= 0) {
        index += offset;
    }
}

void SetSubtreeVisible(bgl::scene::SceneNode& node, bool vis) noexcept {
    node.visible = vis;
    for (auto& ch : node.children) {
        if (ch) {
            SetSubtreeVisible(*ch, vis);
        }
    }
}

std::string ToLowerAscii(std::string_view sv) {
    std::string out{};
    out.reserve(sv.size());
    for (unsigned char c : sv) {
        out.push_back(static_cast<char>((c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c));
    }
    return out;
}

bool ShouldTintCarMaterial(std::string_view matName) {
    const std::string low{ToLowerAscii(matName)};
    const bool isExcluded{low.find("glass") != std::string::npos || low.find("tire") != std::string::npos ||
                          low.find("tyre") != std::string::npos || low.find("carbon") != std::string::npos ||
                          low.find("led") != std::string::npos || low.find("lamp") != std::string::npos ||
                          low.find("light") != std::string::npos || low.find("window") != std::string::npos ||
                          low.find("rubber") != std::string::npos || low.find("rotor") != std::string::npos ||
                          low.find("alcantara") != std::string::npos};
    if (isExcluded) {
        return false;
    }
    return (low.find("paint") != std::string::npos || low.find("body") != std::string::npos ||
            low.find("caliper") != std::string::npos);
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
                                 bgl::scene::Scene& targetScene, bool markDynamic, int overrideMatIdx,
                                 bool disableShadow, const std::unordered_map<int, int>* matRemap) {
    auto copy{std::make_shared<bgl::scene::SceneNode>()};
    copy->name = srcNode->name;
    copy->translation = srcNode->translation;
    copy->rotation = srcNode->rotation;
    copy->scale = srcNode->scale;
    copy->isDynamic = markDynamic;
    copy->castsShadow = disableShadow ? false : srcNode->castsShadow;
    copy->canOcclude = !markDynamic && !disableShadow && srcNode->canOcclude;
    copy->maxRenderDistance = srcNode->maxRenderDistance;
    copy->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(copy);

    if (srcNode->mesh) {
        if (const auto mit{data.meshMap.find(srcNode->mesh.get())}; mit != data.meshMap.end()) {
            if (overrideMatIdx >= 0) {
                auto holoMesh{std::make_shared<bgl::scene::Mesh>()};
                holoMesh->name = mit->second->name + "_Ghost";
                holoMesh->primitives = mit->second->primitives;
                for (auto& prim : holoMesh->primitives) {
                    prim.materialIndex = overrideMatIdx;
                }
                targetScene.meshes.push_back(holoMesh);
                copy->mesh = holoMesh;
            } else if (matRemap && !matRemap->empty()) {
                bool needsClone{false};
                for (const auto& prim : mit->second->primitives) {
                    if (matRemap->contains(prim.materialIndex)) {
                        needsClone = true;
                        break;
                    }
                }
                if (needsClone) {
                    auto tintedMesh{std::make_shared<bgl::scene::Mesh>()};
                    tintedMesh->name = mit->second->name + "_Tinted";
                    tintedMesh->primitives = mit->second->primitives;
                    for (auto& prim : tintedMesh->primitives) {
                        if (const auto rit{matRemap->find(prim.materialIndex)}; rit != matRemap->end()) {
                            prim.materialIndex = rit->second;
                        }
                    }
                    targetScene.meshes.push_back(tintedMesh);
                    copy->mesh = tintedMesh;
                } else {
                    copy->mesh = mit->second;
                }
            } else {
                copy->mesh = mit->second;
            }
        }
    }

    copy->children.reserve(srcNode->children.size());
    for (const auto& ch : srcNode->children) {
        copy->children.push_back(
            CloneSubtree(data, ch, targetScene, markDynamic, overrideMatIdx, disableShadow, matRemap));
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

bgl::core::Result<CarVisualRig> RacerPrefabManager::SpawnCarInternal(std::string_view prefabId,
                                                                     bgl::scene::Scene& targetScene,
                                                                     std::string_view wrapperName,
                                                                     bool attachPlayerLights,
                                                                     bool attachSingleHeadlight, bool ghostHologram,
                                                                     const std::optional<glm::vec3>& paintTint) {
    if (auto r{RegisterInScene(prefabId, targetScene)}; !r) {
        return std::unexpected(r.error());
    }
    const PrefabData& data{prefabs_.at(std::string{prefabId})};

    int ghostMatIdx{-1};
    std::unordered_map<int, int> matRemap{};
    if (ghostHologram) {
        bgl::scene::Material holo{};
        holo.name = "Ghost_Cyan_Hologram";
        holo.baseColorFactor = {0.14f, 0.88f, 1.0f, 0.42f};
        holo.metallicFactor = 0.05f;
        holo.roughnessFactor = 0.14f;
        holo.transmissionFactor = 0.78f;
        holo.emissiveFactor = {0.10f, 0.82f, 1.0f};
        holo.emissiveStrength = 1.35f;
        holo.alphaMode = bgl::scene::AlphaMode::Blend;
        ghostMatIdx = static_cast<int>(targetScene.materials.size());
        targetScene.materials.push_back(holo);
    } else if (paintTint.has_value()) {
        for (const auto& [srcMeshPtr, regMesh] : data.meshMap) {
            (void)srcMeshPtr;
            if (!regMesh) continue;
            for (const auto& prim : regMesh->primitives) {
                const int mIdx{prim.materialIndex};
                if (mIdx < 0 || static_cast<size_t>(mIdx) >= targetScene.materials.size() || matRemap.contains(mIdx)) {
                    continue;
                }
                const auto& baseMat{targetScene.materials[static_cast<size_t>(mIdx)]};
                if (ShouldTintCarMaterial(baseMat.name)) {
                    bgl::scene::Material tinted{baseMat};
                    tinted.name = std::format("{}_{}", baseMat.name, wrapperName);
                    tinted.baseColorFactor = glm::vec4{*paintTint, 1.0f};
                    const int newIdx{static_cast<int>(targetScene.materials.size())};
                    targetScene.materials.push_back(std::move(tinted));
                    matRemap.emplace(mIdx, newIdx);
                }
            }
        }
    }

    CarVisualRig rig{};
    auto wrapper{std::make_shared<bgl::scene::SceneNode>()};
    wrapper->name = std::string{wrapperName};
    wrapper->isDynamic = true;
    wrapper->canOcclude = false;
    wrapper->castsShadow = !ghostHologram;
    wrapper->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(wrapper);

    for (const auto& srcRoot : data.sourceScene->rootNodes) {
        wrapper->children.push_back(
            CloneSubtree(data, srcRoot, targetScene, true, ghostMatIdx, ghostHologram, &matRemap));
    }
    if (ghostHologram) {
        SetSubtreeVisible(*wrapper, false);
        wrapper->scale = glm::vec3{0.0f};
    }
    wrapper->UpdateLocalTransform();
    wrapper->UpdateTransforms(glm::mat4{1.0f});
    targetScene.rootNodes.push_back(wrapper);

    rig.wrapperRoot = wrapper;
    rig.chassisSprung = FindNode(wrapper, "Chassis_Sprung");
    rig.brakelightNode = FindNode(wrapper, "Brakelight_Red_LED");
    rig.wheelHubs[0] = FindNode(wrapper, "Wheel_Hub_FL");
    rig.wheelHubs[1] = FindNode(wrapper, "Wheel_Hub_FR");
    rig.wheelHubs[2] = FindNode(wrapper, "Wheel_Hub_RL");
    rig.wheelHubs[3] = FindNode(wrapper, "Wheel_Hub_RR");
    rig.wheelFL = FindNode(wrapper, "Wheel_FL");
    rig.wheelFR = FindNode(wrapper, "Wheel_FR");
    rig.wheelRL = FindNode(wrapper, "Wheel_RL");
    rig.wheelRR = FindNode(wrapper, "Wheel_RR");
    rig.exhaustL = FindNode(wrapper, "Socket_Exhaust_L");
    rig.exhaustR = FindNode(wrapper, "Socket_Exhaust_R");
    rig.flameL = FindNode(wrapper, "Socket_Flame_L");
    rig.flameR = FindNode(wrapper, "Socket_Flame_R");
    rig.smokeRL = FindNode(wrapper, "Socket_Smoke_RL");
    rig.smokeRR = FindNode(wrapper, "Socket_Smoke_RR");
    rig.headlightL = FindNode(wrapper, "Socket_Headlight_L");
    rig.headlightR = FindNode(wrapper, "Socket_Headlight_R");
    rig.taillightCenter = FindNode(wrapper, "Socket_Taillight_Center");
    rig.aeroWingFlap = FindNode(wrapper, "Aero_Wing_Flap");
    rig.wiperL = FindNode(wrapper, "Wiper_L");
    rig.wiperR = FindNode(wrapper, "Wiper_R");
    rig.driverWheelRig = FindNode(wrapper, "Driver_Wheel_Rig");
    rig.driverHelmet = FindNode(wrapper, "Driver_Helmet");
    rig.coolingFan = FindNode(wrapper, "Cooling_Fan");
    static constexpr std::array<const char*, 4> kCorners{"FL", "FR", "RL", "RR"};
    for (size_t i{0}; i < 4u; ++i) {
        rig.suspensionArms[i] = FindNode(wrapper, std::format("Suspension_Arm_{}", kCorners[i]));
        rig.brakeGlows[i] = FindNode(wrapper, std::format("Brake_Glow_{}", kCorners[i]));
        if (rig.suspensionArms[i]) rig.suspArmBaseRot[i] = rig.suspensionArms[i]->rotation;
        if (rig.brakeGlows[i]) rig.brakeGlows[i]->visible = false;
    }
    if (rig.aeroWingFlap) rig.aeroWingBaseRot = rig.aeroWingFlap->rotation;
    if (rig.wiperL) rig.wiperBaseRotL = rig.wiperL->rotation;
    if (rig.wiperR) rig.wiperBaseRotR = rig.wiperR->rotation;
    if (rig.driverWheelRig) rig.driverWheelBaseRot = rig.driverWheelRig->rotation;
    if (rig.driverHelmet) rig.driverHelmetBaseRot = rig.driverHelmet->rotation;
    if (rig.coolingFan) rig.coolingFanBaseRot = rig.coolingFan->rotation;

    if (rig.chassisSprung) {
        rig.chassisBasePos = rig.chassisSprung->translation;
        rig.chassisBaseRot = rig.chassisSprung->rotation;
    }
    for (size_t i{0}; i < 4u; ++i) {
        if (rig.wheelHubs[i]) {
            rig.wheelHubBasePos[i] = rig.wheelHubs[i]->translation;
            rig.wheelHubBaseRot[i] = rig.wheelHubs[i]->rotation;
        }
    }
    if (rig.wheelFL)
        rig.wheelBaseRot[0] = rig.wheelFL->rotation;
    if (rig.wheelFR)
        rig.wheelBaseRot[1] = rig.wheelFR->rotation;
    if (rig.wheelRL)
        rig.wheelBaseRot[2] = rig.wheelRL->rotation;
    if (rig.wheelRR)
        rig.wheelBaseRot[3] = rig.wheelRR->rotation;

    // Attach Forward+ lights within the 32-light budget via KHR_lights_punctual SceneNode::lightIndex
    auto attachLightNode = [&](const std::shared_ptr<bgl::scene::SceneNode>& parentNode, const glm::vec3& localPos,
                               const glm::quat& localRot, const bgl::scene::PunctualLight& lightDef) -> int {
        const int idx{static_cast<int>(targetScene.lights.size())};
        targetScene.lights.push_back(lightDef);
        auto ln{std::make_shared<bgl::scene::SceneNode>()};
        ln->name = lightDef.name + "_Node";
        ln->translation = localPos;
        ln->rotation = localRot;
        ln->isDynamic = true;
        ln->canOcclude = false;
        ln->castsShadow = false;
        ln->lightIndex = idx;
        ln->nodeIndex = static_cast<int>(targetScene.allNodes.size());
        ln->UpdateLocalTransform();
        targetScene.allNodes.push_back(ln);
        if (parentNode) {
            parentNode->children.push_back(ln);
        } else {
            wrapper->children.push_back(ln);
        }
        return idx;
    };

    const glm::quat spotTilt{glm::angleAxis(glm::radians(-6.0f), glm::vec3{1.0f, 0.0f, 0.0f})};
    if (attachPlayerLights && targetScene.lights.size() + 3u <= 32u) {
        bgl::scene::PunctualLight spotL{};
        spotL.name = "PlayerHeadlightL";
        spotL.type = bgl::scene::LightType::Spot;
        spotL.color = {0.92f, 0.96f, 1.0f};
        spotL.intensity = 22.0f;
        spotL.range = 65.0f;
        spotL.innerConeAngle = glm::radians(16.0f);
        spotL.outerConeAngle = glm::radians(34.0f);
        rig.headlightLightIdxL = attachLightNode(rig.headlightL, glm::vec3{0.0f}, spotTilt, spotL);

        bgl::scene::PunctualLight spotR{spotL};
        spotR.name = "PlayerHeadlightR";
        rig.headlightLightIdxR = attachLightNode(rig.headlightR, glm::vec3{0.0f}, spotTilt, spotR);

        bgl::scene::PunctualLight tail{};
        tail.name = "PlayerTaillight";
        tail.type = bgl::scene::LightType::Point;
        tail.color = {0.95f, 0.08f, 0.08f};
        tail.intensity = 1.1f;
        tail.range = 6.5f;
        rig.taillightLightIdx = attachLightNode(rig.taillightCenter, glm::vec3{0.0f, 0.0f, 0.40f},
                                                glm::quat{1, 0, 0, 0}, tail);
    } else if (attachSingleHeadlight && targetScene.lights.size() + 1u <= 32u) {
        bgl::scene::PunctualLight spot{};
        spot.name = std::string{wrapperName} + "_Headlight";
        spot.type = bgl::scene::LightType::Spot;
        spot.color = {0.95f, 0.96f, 1.0f};
        spot.intensity = 18.0f;
        spot.range = 52.0f;
        spot.innerConeAngle = glm::radians(18.0f);
        spot.outerConeAngle = glm::radians(36.0f);
        rig.headlightLightIdxL = attachLightNode(rig.headlightL, glm::vec3{0.0f}, spotTilt, spot);
    }

    return rig;
}

bgl::core::Result<CarVisualRig> RacerPrefabManager::SpawnPlayerCar(std::string_view prefabId,
                                                                   bgl::scene::Scene& targetScene,
                                                                   const std::optional<glm::vec3>& paintTint) {
    return SpawnCarInternal(prefabId, targetScene, "PlayerCarWrapper", true, false, false, paintTint);
}

bgl::core::Result<CarVisualRig> RacerPrefabManager::SpawnRivalCar(std::string_view prefabId,
                                                                  bgl::scene::Scene& targetScene,
                                                                  const glm::vec3& tint, bool attachHeadlight) {
    return SpawnCarInternal(prefabId, targetScene, std::format("RivalCar_{}", prefabId), false, attachHeadlight, false,
                            tint);
}

bgl::core::Result<CarVisualRig> RacerPrefabManager::SpawnGhostCar(std::string_view prefabId,
                                                                  bgl::scene::Scene& targetScene) {
    return SpawnCarInternal(prefabId, targetScene, "GhostCarWrapper", false, false, true);
}

void RacerPrefabManager::SyncCarPose(bgl::scene::Scene& targetScene, CarVisualRig& rig, const glm::vec3& pos,
                                     const glm::quat& groundRot, float chassisHeaveM, float chassisPitchRad,
                                     float chassisRollRad, const std::array<float, 4>& wheelSpinRad,
                                     const std::array<float, 4>& wheelSteerRad,
                                     const std::array<float, 4>& wheelOffsetY,
                                     const std::array<float, 4>& wheelCamberRad, bool isBraking, bool isNight,
                                     float activeAeroPitchRad, float brakeHeat01, float frontSteerRad, bool isRain,
                                     float animTimeSec, float rpm01) noexcept {
    if (!rig.wrapperRoot) {
        return;
    }

    const glm::quat pitchQuat{glm::angleAxis(chassisPitchRad, glm::vec3{1.0f, 0.0f, 0.0f})};
    const glm::quat rollQuat{glm::angleAxis(chassisRollRad, glm::vec3{0.0f, 0.0f, 1.0f})};

    if (rig.chassisSprung) {
        // Decoupled hierarchy: wrapperRoot stays flush on the road; only Chassis_Sprung pitches/rolls/heaves!
        rig.wrapperRoot->translation = pos;
        rig.wrapperRoot->rotation = groundRot;
        rig.wrapperRoot->UpdateLocalTransform();

        rig.chassisSprung->translation = rig.chassisBasePos + glm::vec3{0.0f, chassisHeaveM, 0.0f};
        rig.chassisSprung->rotation = glm::normalize(rig.chassisBaseRot * pitchQuat * rollQuat);
        rig.chassisSprung->UpdateLocalTransform();
    } else {
        // Fallback for older GLBs without Chassis_Sprung
        rig.wrapperRoot->translation = pos + glm::vec3{0.0f, chassisHeaveM, 0.0f};
        rig.wrapperRoot->rotation = glm::normalize(groundRot * pitchQuat * rollQuat);
        rig.wrapperRoot->UpdateLocalTransform();
    }

    const std::array<std::shared_ptr<bgl::scene::SceneNode>, 4> wheels{rig.wheelFL, rig.wheelFR, rig.wheelRL,
                                                                       rig.wheelRR};
    for (size_t i{0}; i < 4u; ++i) {
        if (rig.wheelHubs[i]) {
            // Wheel_Hub_* handles suspension Y travel, Ackermann steering, and dynamic camber (caliper moves with hub!)
            const glm::quat qSteer{glm::angleAxis(wheelSteerRad[i], glm::vec3{0.0f, 1.0f, 0.0f})};
            const glm::quat qCamber{glm::angleAxis(wheelCamberRad[i], glm::vec3{0.0f, 0.0f, 1.0f})};
            rig.wheelHubs[i]->translation = rig.wheelHubBasePos[i] + glm::vec3{0.0f, wheelOffsetY[i], 0.0f};
            rig.wheelHubs[i]->rotation = glm::normalize(rig.wheelHubBaseRot[i] * qSteer * qCamber);
            rig.wheelHubs[i]->UpdateLocalTransform();

            // Wheel_* spins purely around local X so Caliper_* NEVER rotates with the tire!
            if (wheels[i]) {
                const glm::quat qSpin{glm::angleAxis(-wheelSpinRad[i], glm::vec3{1.0f, 0.0f, 0.0f})};
                wheels[i]->rotation = glm::normalize(rig.wheelBaseRot[i] * qSpin);
                wheels[i]->UpdateLocalTransform();
            }
        } else if (wheels[i]) {
            const glm::quat qSteer{glm::angleAxis(wheelSteerRad[i], glm::vec3{0.0f, 1.0f, 0.0f})};
            const glm::quat qSpin{glm::angleAxis(-wheelSpinRad[i], glm::vec3{1.0f, 0.0f, 0.0f})};
            wheels[i]->rotation = glm::normalize(rig.wheelBaseRot[i] * qSteer * qSpin);
            wheels[i]->UpdateLocalTransform();
        }
    }

    if (rig.brakelightNode) {
        rig.brakelightNode->visible = isBraking;
    }

    // Block H2 live mechanical animations (wing, wipers, steering wheel, helmet, cooling fan, wishbones, brake glow)
    if (rig.aeroWingFlap) {
        rig.aeroWingFlap->rotation =
            glm::normalize(rig.aeroWingBaseRot * glm::angleAxis(activeAeroPitchRad, glm::vec3{1.0f, 0.0f, 0.0f}));
        rig.aeroWingFlap->UpdateLocalTransform();
    }
    if (rig.wiperL || rig.wiperR) {
        const float wiperDt{(rig.prevWiperTime >= 0.0f) ? std::clamp(animTimeSec - rig.prevWiperTime, 0.0f, 0.1f)
                                                        : (1.0f / 60.0f)};
        rig.prevWiperTime = animTimeSec;
        if (isRain) {
            rig.wiperPhase = std::fmod(rig.wiperPhase + wiperDt * 1.15f, 1.0f);
            const float cyc{0.5f - 0.5f * std::cos(rig.wiperPhase * glm::two_pi<float>())};
            const float t{std::clamp((cyc - 0.05f) / 0.90f, 0.0f, 1.0f)};
            const float smoothCyc{t * t * (3.0f - 2.0f * t)};
            rig.wiperAngle = glm::radians(72.0f) * smoothCyc;
        } else {
            rig.wiperAngle *= std::exp(-7.0f * wiperDt);
            if (std::abs(rig.wiperAngle) < 0.002f) {
                rig.wiperAngle = 0.0f;
                rig.wiperPhase = 0.0f;
            }
        }
        if (rig.wiperL) {
            rig.wiperL->rotation =
                glm::normalize(rig.wiperBaseRotL * glm::angleAxis(rig.wiperAngle, glm::vec3{0.0f, 0.0f, 1.0f}));
            rig.wiperL->UpdateLocalTransform();
        }
        if (rig.wiperR) {
            rig.wiperR->rotation =
                glm::normalize(rig.wiperBaseRotR * glm::angleAxis(rig.wiperAngle, glm::vec3{0.0f, 0.0f, 1.0f}));
            rig.wiperR->UpdateLocalTransform();
        }
    }
    if (rig.driverWheelRig) {
        rig.driverWheelRig->rotation = glm::normalize(
            rig.driverWheelBaseRot * glm::angleAxis(-frontSteerRad * 1.9f, glm::vec3{0.0f, 0.0f, 1.0f}));
        rig.driverWheelRig->UpdateLocalTransform();
    }
    if (rig.driverHelmet) {
        rig.driverHelmet->rotation = glm::normalize(
            rig.driverHelmetBaseRot *
            glm::angleAxis(-frontSteerRad * 0.14f, glm::vec3{0.0f, 0.0f, 1.0f}) *
            glm::angleAxis(chassisPitchRad * 0.5f, glm::vec3{1.0f, 0.0f, 0.0f}));
        rig.driverHelmet->UpdateLocalTransform();
    }
    if (rig.coolingFan) {
        const float fanAng{animTimeSec * (8.0f + 22.0f * rpm01)};
        rig.coolingFan->rotation =
            glm::normalize(rig.coolingFanBaseRot * glm::angleAxis(fanAng, glm::vec3{0.0f, 0.0f, 1.0f}));
        rig.coolingFan->UpdateLocalTransform();
    }
    for (size_t i{0}; i < 4u; ++i) {
        if (rig.suspensionArms[i]) {
            const float sgn{(i == 0u || i == 2u) ? -1.0f : 1.0f};
            const float armAng{sgn * std::atan2(wheelOffsetY[i], 0.42f)};
            rig.suspensionArms[i]->rotation =
                glm::normalize(rig.suspArmBaseRot[i] * glm::angleAxis(armAng, glm::vec3{0.0f, 0.0f, 1.0f}));
            rig.suspensionArms[i]->UpdateLocalTransform();
        }
        if (rig.brakeGlows[i]) {
            const float glow01{std::clamp((brakeHeat01 - 0.18f) / 0.72f, 0.0f, 1.0f)};
            rig.brakeGlows[i]->visible = (glow01 > 0.01f);
            if (glow01 > 0.01f) {
                const float s{0.78f + 0.28f * glow01};
                rig.brakeGlows[i]->scale = glm::vec3{s, s, s};
                rig.brakeGlows[i]->UpdateLocalTransform();
            }
        }
    }

    rig.wrapperRoot->UpdateTransforms(glm::mat4{1.0f});

    // Update attached Forward+ headlights & subtle rear taillight intensity (never blows out bumper!)
    const float headInt{isNight ? 55.0f : 10.0f};
    if (rig.headlightLightIdxL >= 0 && static_cast<size_t>(rig.headlightLightIdxL) < targetScene.lights.size()) {
        targetScene.lights[static_cast<size_t>(rig.headlightLightIdxL)].intensity = headInt;
    }
    if (rig.headlightLightIdxR >= 0 && static_cast<size_t>(rig.headlightLightIdxR) < targetScene.lights.size()) {
        targetScene.lights[static_cast<size_t>(rig.headlightLightIdxR)].intensity = headInt;
    }
    if (rig.taillightLightIdx >= 0 && static_cast<size_t>(rig.taillightLightIdx) < targetScene.lights.size()) {
        auto& l{targetScene.lights[static_cast<size_t>(rig.taillightLightIdx)]};
        l.color = isBraking ? glm::vec3{1.0f, 0.12f, 0.10f} : glm::vec3{0.95f, 0.08f, 0.08f};
        l.intensity = isBraking ? (isNight ? 6.5f : 3.0f) : (isNight ? 2.4f : 0.85f);
    }

    ++targetScene.transformVersion_;
}

void RacerPrefabManager::SyncGhostPose(bgl::scene::Scene& targetScene, CarVisualRig& rig, const glm::vec3& pos,
                                       float yawRad, float pitchRad, float rollRad, bool visible) noexcept {
    if (!rig.wrapperRoot) {
        return;
    }
    SetSubtreeVisible(*rig.wrapperRoot, visible);
    rig.wrapperRoot->scale = visible ? glm::vec3{1.0f} : glm::vec3{0.0f};
    if (visible) {
        const glm::quat qYaw{glm::angleAxis(yawRad, glm::vec3{0.0f, 1.0f, 0.0f})};
        const glm::quat qPitch{glm::angleAxis(pitchRad, glm::vec3{1.0f, 0.0f, 0.0f})};
        const glm::quat qRoll{glm::angleAxis(rollRad, glm::vec3{0.0f, 0.0f, 1.0f})};
        rig.wrapperRoot->translation = pos;
        rig.wrapperRoot->rotation = glm::normalize(qYaw * qPitch * qRoll);
    }
    rig.wrapperRoot->UpdateLocalTransform();
    rig.wrapperRoot->UpdateTransforms(glm::mat4{1.0f});
    ++targetScene.transformVersion_;
}

void RacerPrefabManager::UpdateStartLights(bgl::scene::Scene& targetScene, SceneryAnimHandles& anims,
                                           const sim::RaceSessionState& session) noexcept {
    int redCount{0};
    bool greenOn{false};
    if (session.phase == sim::RacePhase::Countdown) {
        if (session.countdownTimer > 1.8f) {
            redCount = 1;
        } else if (session.countdownTimer > 0.9f) {
            redCount = 2;
        } else {
            redCount = 3;
        }
    } else if (session.phase == sim::RacePhase::Racing && session.totalRaceTimeSec < 2.0) {
        greenOn = true;
    }

    for (size_t li{0}; li < 4u; ++li) {
        if (anims.startLamps[li]) {
            anims.startLamps[li]->visible = (!greenOn && static_cast<int>(li) < redCount);
        }
        if (anims.startLampGreens[li]) {
            anims.startLampGreens[li]->visible = greenOn;
        }
    }

    const glm::vec3 glowColor{greenOn ? glm::vec3{0.18f, 1.0f, 0.42f}
                                      : ((redCount > 0) ? glm::vec3{1.0f, 0.24f, 0.16f}
                                                        : glm::vec3{0.22f, 0.90f, 1.0f})};
    const float glowInt{greenOn ? 32.0f : ((redCount > 0) ? 26.0f : 18.0f)};
    for (const int idx : anims.startArchLightIndices) {
        if (idx >= 0 && static_cast<size_t>(idx) < targetScene.lights.size()) {
            targetScene.lights[static_cast<size_t>(idx)].color = glowColor;
            targetScene.lights[static_cast<size_t>(idx)].intensity = glowInt;
        }
    }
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

bgl::core::Result<std::shared_ptr<bgl::scene::SceneNode>>
RacerPrefabManager::SpawnStaticLandmark(std::string_view prefabId, bgl::scene::Scene& targetScene,
                                        const glm::vec3& worldPos, float yawRad, float scale, float maxRenderDistance,
                                        bool markDynamic) {
    if (auto r{RegisterInScene(prefabId, targetScene)}; !r) {
        return std::unexpected(r.error());
    }
    const PrefabData& data{prefabs_.at(std::string{prefabId})};
    auto wrapper{std::make_shared<bgl::scene::SceneNode>()};
    wrapper->name = std::format("Landmark_{}", prefabId);
    wrapper->translation = worldPos;
    wrapper->rotation = glm::angleAxis(yawRad, glm::vec3{0.0f, 1.0f, 0.0f});
    wrapper->scale = glm::vec3{scale};
    wrapper->isDynamic = markDynamic;
    wrapper->canOcclude = false;
    wrapper->castsShadow = true;
    wrapper->maxRenderDistance = maxRenderDistance;
    wrapper->nodeIndex = static_cast<int>(targetScene.allNodes.size());
    targetScene.allNodes.push_back(wrapper);

    for (const auto& srcRoot : data.sourceScene->rootNodes) {
        auto child{CloneSubtree(data, srcRoot, targetScene, markDynamic)};
        child->canOcclude = false;
        child->maxRenderDistance = maxRenderDistance;
        wrapper->children.push_back(std::move(child));
    }
    wrapper->UpdateLocalTransform();
    wrapper->UpdateTransforms(glm::mat4{1.0f});
    targetScene.rootNodes.push_back(wrapper);
    return wrapper;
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
                                              bgl::scene::Scene& targetScene, SceneryAnimHandles* outAnims) {
    if (!track.IsBuilt()) {
        return;
    }
    if (outAnims) {
        outAnims->Clear();
    }

    const std::string& biome{trackDef.theme.biome};
    auto resolvePrefabId = [this, &biome](const std::string& prefabFile) -> std::string {
        const std::string stem{biome + "_" + std::filesystem::path{prefabFile}.stem().string()};
        if (!HasPrefab(stem)) {
            const std::string rel{std::format("assets/models/{}/{}", biome, prefabFile)};
            if (auto r{LoadPrefab(stem, rel)}; !r) {
                // Fallback to shared beach props (e.g. chevron_sign.glb, streetlamp.glb)
                const std::string fallbackRel{std::format("assets/models/beach/{}", prefabFile)};
                if (auto r2{LoadPrefab(stem, fallbackRel)}; !r2) {
                    BGL_LOG_WARN("Skipping scenery prefab '{}': {}", prefabFile, r.error());
                    return {};
                }
            }
        }
        return stem;
    };

    uint32_t rngState{0xC0A57101u};
    auto nextFloat01 = [&rngState]() noexcept -> float {
        rngState += 0x9E3779B9u;
        uint32_t z{rngState};
        z = (z ^ (z >> 16u)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13u)) * 0xC2B2AE35u;
        z = z ^ (z >> 16u);
        return static_cast<float>(z & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    };

    // 1. Landmarks + dynamic animated props (boats, birds, tumbleweeds, start arch lamps, lighthouse beam)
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
        const bool isOceanAnim{(lm.prefab == "sailboat.glb" || lm.prefab == "yacht_a.glb" ||
                                lm.prefab == "buoy.glb" || lm.prefab == "ferry_boat.glb" ||
                                lm.prefab == "cruise_ship.glb")};
        const bool isBird{(lm.prefab == "seagull.glb" || lm.prefab == "hawk.glb")};
        const bool isTumble{(lm.prefab == "tumbleweed.glb")};
        const bool isFerris{(lm.prefab == "ferris_wheel.glb")};
        const bool isDrone{(lm.prefab == "drone_cam.glb")};
        const bool isDynamic{isOceanAnim || isBird || isTumble || isFerris || isDrone};

        float effScale{lm.scale};
        // Arch-Clamp: enforce minimum clear width for road-spanning gantries and rock arches
        if (lm.alignToTrack && (lm.prefab == "start_arch.glb" || lm.prefab == "rock_arch.glb" ||
                                lm.prefab == "highway_gantry.glb")) {
            const sim::TrackSample smp{track.EvaluateAtS(track.WrapS(lm.s))};
            const float reqWidth{smp.width + 3.0f};
            const float baseClear{(lm.prefab == "rock_arch.glb") ? 22.0f : 19.6f};
            if (baseClear * effScale < reqWidth) {
                effScale = reqWidth / baseClear;
                BGL_LOG_WARN("Arch-Clamp upscaled '{}' at s={:.1f} to scale={:.2f} (clearWidth >= {:.1f} m)",
                             lm.prefab, lm.s, effScale, reqWidth);
            }
        }

        auto nodeRes{SpawnStaticLandmark(id, targetScene, pos, yawRad, effScale, 0.0f, isDynamic)};
        if (!nodeRes) {
            BGL_LOG_WARN("Failed spawning landmark '{}': {}", lm.prefab, nodeRes.error());
            continue;
        }
        auto node{*nodeRes};
        if (outAnims) {
            if (lm.prefab == "waterfall_ribbon.glb") {
                outAnims->waterfallPositions.push_back(pos);
            }
            if (isOceanAnim) {
                outAnims->oceanProps.push_back({node, nullptr, nullptr, nullptr, {}, pos, yawRad, nextFloat01() * 6.283f});
            } else if (isBird) {
                outAnims->flyingBirds.push_back({node, FindNode(node, "Wing_L"), FindNode(node, "Wing_R"), nullptr, {},
                                                 pos, yawRad, nextFloat01() * 6.283f});
            } else if (isTumble) {
                outAnims->tumbleweeds.push_back(
                    {node, nullptr, nullptr, nullptr, {}, pos, yawRad, nextFloat01() * 6.283f});
            } else if (isFerris) {
                outAnims->rotatingProps.push_back(
                    {node, nullptr, nullptr, FindNode(node, "Wheel_Rotor"), {}, pos, yawRad, 0.0f});
            } else if (isDrone) {
                AnimatedPropHandle dh{node, nullptr, nullptr, nullptr, {}, pos, yawRad, nextFloat01() * 6.283f};
                for (size_t ri{0}; ri < 4u; ++ri) {
                    dh.droneRotors[ri] = FindNode(node, std::format("Rotor_{}", ri));
                }
                outAnims->drones.push_back(std::move(dh));
            } else if (lm.prefab == "start_arch.glb") {
                bgl::scene::Material greenLampMat{};
                greenLampMat.name = "StartLamp_Green_Mat";
                greenLampMat.baseColorFactor = {0.18f, 1.0f, 0.36f, 1.0f};
                greenLampMat.roughnessFactor = 0.20f;
                greenLampMat.emissiveFactor = {0.18f, 1.0f, 0.36f};
                greenLampMat.emissiveStrength = 2.6f;
                const int greenMatIdx{static_cast<int>(targetScene.materials.size())};
                targetScene.materials.push_back(greenLampMat);

                for (size_t li{0}; li < 4u; ++li) {
                    auto redLamp{FindNode(node, std::format("StartLamp_{}", li))};
                    outAnims->startLamps[li] = redLamp;
                    if (redLamp && redLamp->mesh) {
                        auto greenMesh{std::make_shared<bgl::scene::Mesh>()};
                        greenMesh->name = std::format("StartLampGreen_Mesh_{}", li);
                        greenMesh->primitives = redLamp->mesh->primitives;
                        for (auto& prim : greenMesh->primitives) {
                            prim.materialIndex = greenMatIdx;
                        }
                        targetScene.meshes.push_back(greenMesh);

                        auto greenNode{std::make_shared<bgl::scene::SceneNode>()};
                        greenNode->name = std::format("StartLampGreen_{}", li);
                        greenNode->translation = redLamp->translation;
                        greenNode->rotation = redLamp->rotation;
                        greenNode->scale = redLamp->scale;
                        greenNode->mesh = greenMesh;
                        greenNode->visible = false;
                        greenNode->castsShadow = false;
                        greenNode->canOcclude = false;
                        greenNode->isDynamic = true;
                        greenNode->nodeIndex = static_cast<int>(targetScene.allNodes.size());
                        greenNode->UpdateLocalTransform();
                        targetScene.allNodes.push_back(greenNode);
                        if (auto parent{redLamp->parent.lock()}) {
                            parent->children.push_back(greenNode);
                        } else {
                            node->children.push_back(greenNode);
                        }
                        outAnims->startLampGreens[li] = greenNode;
                    }
                }
                if (targetScene.lights.size() + 2u <= 32u) {
                    size_t archLightSlot{0};
                    for (float sx : {-5.5f, 5.5f}) {
                        bgl::scene::PunctualLight al{};
                        al.name = "StartArchGlow";
                        al.type = bgl::scene::LightType::Point;
                        al.color = {0.22f, 0.90f, 1.0f};
                        al.intensity = 18.0f;
                        al.range = 24.0f;
                        const int idx{static_cast<int>(targetScene.lights.size())};
                        targetScene.lights.push_back(al);
                        outAnims->startArchLightIndices[archLightSlot++] = idx;
                        auto ln{std::make_shared<bgl::scene::SceneNode>()};
                        ln->name = "StartArchGlow_Node";
                        ln->translation = pos + glm::vec3{sx, 6.2f, 0.0f};
                        ln->lightIndex = idx;
                        ln->nodeIndex = static_cast<int>(targetScene.allNodes.size());
                        ln->UpdateLocalTransform();
                        ln->UpdateTransforms(glm::mat4{1.0f});
                        targetScene.allNodes.push_back(ln);
                        targetScene.rootNodes.push_back(ln);
                    }
                }
            } else if (lm.prefab == "lighthouse.glb" && targetScene.lights.size() < 32u) {
                bgl::scene::PunctualLight lh{};
                lh.name = "LighthouseSpot";
                lh.type = bgl::scene::LightType::Spot;
                lh.color = {1.0f, 0.92f, 0.68f};
                lh.intensity = 85.0f;
                lh.range = 240.0f;
                lh.innerConeAngle = glm::radians(10.0f);
                lh.outerConeAngle = glm::radians(22.0f);
                const int idx{static_cast<int>(targetScene.lights.size())};
                targetScene.lights.push_back(lh);
                auto ln{std::make_shared<bgl::scene::SceneNode>()};
                ln->name = "LighthouseSpot_Node";
                ln->translation = pos + glm::vec3{0.0f, 21.0f * lm.scale, 0.0f};
                ln->isDynamic = true;
                ln->lightIndex = idx;
                ln->nodeIndex = static_cast<int>(targetScene.allNodes.size());
                ln->UpdateLocalTransform();
                ln->UpdateTransforms(glm::mat4{1.0f});
                targetScene.allNodes.push_back(ln);
                targetScene.rootNodes.push_back(ln);
                outAnims->lighthouseLightIdx = idx;
                outAnims->lighthouseSpotNode = ln;
                outAnims->lighthousePos = ln->translation;
            }
        }
    }

    // 2. Deterministic prop zones (supporting surface: "terrain" | "ocean")
    std::unordered_map<std::string, std::vector<PropInstance>> batches{};
    const float totalLen{track.GetTotalLength()};
    uint32_t lampLightCount{0};

    for (const auto& zone : trackDef.propZones) {
        if (zone.prefabs.empty() || zone.spacingM <= 0.5f) {
            continue;
        }
        const bool isOceanSurface{(zone.surface == "ocean")};
        const float sMaxClamped{std::min(zone.sMax, totalLen)};
        for (float s{std::max(0.0f, zone.sMin)}; s < sMaxClamped; s += zone.spacingM) {
            const sim::TrackSample smp{track.EvaluateAtS(track.WrapS(s))};
            if (smp.isTunnel) {
                continue;
            }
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
                if (isChevron || prefabFile == "streetlamp.glb") {
                    pos.y = smp.pos.y;
                } else if (isOceanSurface) {
                    const float groundY{EvaluateBiomeTerrainHeight(pos.x, pos.z, track, biome)};
                    if (groundY > trackDef.theme.oceanLevelY - 0.8f) {
                        return; // Only spawn ocean props in water!
                    }
                    pos.y = trackDef.theme.oceanLevelY - 0.12f;
                } else {
                    const float groundY{EvaluateBiomeTerrainHeight(pos.x, pos.z, track, biome)};
                    if (trackDef.theme.hasOcean && groundY < trackDef.theme.oceanLevelY + 0.18f &&
                        prefabFile != "rock_islet.glb") {
                        return; // Keep land props out of water
                    }
                    const bool isWideCliff{prefabFile == "cliff_a.glb" || prefabFile == "cliff_b.glb" ||
                                           prefabFile == "rock_islet.glb"};
                    if (isWideCliff) {
                        constexpr float kSampleR{5.5f};
                        const float minCornerY{std::min({
                            groundY,
                            EvaluateBiomeTerrainHeight(pos.x + kSampleR, pos.z, track, biome),
                            EvaluateBiomeTerrainHeight(pos.x - kSampleR, pos.z, track, biome),
                            EvaluateBiomeTerrainHeight(pos.x, pos.z + kSampleR, track, biome),
                            EvaluateBiomeTerrainHeight(pos.x, pos.z - kSampleR, track, biome),
                        })};
                        pos.y = minCornerY - 1.35f;
                    } else if (prefabFile.find("rock") != std::string::npos ||
                               prefabFile.find("boulder") != std::string::npos) {
                        pos.y = groundY - 0.28f;
                    } else {
                        pos.y = groundY - 0.08f;
                    }
                }

                const float trackYaw{std::atan2(smp.tangent.x, -smp.tangent.z)};
                float yawRad{trackYaw};
                if (isChevron) {
                    yawRad = trackYaw + (sideSign * 0.18f);
                } else if (prefabFile == "streetlamp.glb") {
                    yawRad = trackYaw + ((sideSign < 0.0f) ? 0.0f : 3.14159265f);
                    if (outAnims && outAnims->streetlampPositions.size() < 32u) {
                        outAnims->streetlampPositions.push_back(pos + glm::vec3{0.0f, 6.2f, 0.0f});
                    }
                    // Add selected streetlamp point lights within Forward+ 32-light budget
                    if (lampLightCount < 8u && targetScene.lights.size() < 29u &&
                        (static_cast<int>(s) % 96 < static_cast<int>(zone.spacingM))) {
                        bgl::scene::PunctualLight sl{};
                        sl.name = "StreetlampLight";
                        sl.type = bgl::scene::LightType::Point;
                        sl.color = {1.0f, 0.88f, 0.62f};
                        sl.intensity = 16.0f;
                        sl.range = 22.0f;
                        const int idx{static_cast<int>(targetScene.lights.size())};
                        targetScene.lights.push_back(sl);
                        auto ln{std::make_shared<bgl::scene::SceneNode>()};
                        ln->name = "StreetlampLight_Node";
                        ln->translation = pos + glm::vec3{0.0f, 6.0f, 0.0f};
                        ln->lightIndex = idx;
                        ln->nodeIndex = static_cast<int>(targetScene.allNodes.size());
                        ln->UpdateLocalTransform();
                        ln->UpdateTransforms(glm::mat4{1.0f});
                        targetScene.allNodes.push_back(ln);
                        targetScene.rootNodes.push_back(ln);
                        ++lampLightCount;
                    }
                } else if (prefabFile == "wooden_fence.glb") {
                    yawRad = trackYaw;
                } else {
                    yawRad = nextFloat01() * 6.2831853f;
                }

                const float scale{(isChevron || prefabFile == "streetlamp.glb" || prefabFile == "wooden_fence.glb")
                                      ? 1.0f
                                      : glm::mix(0.84f, 1.24f, nextFloat01())};
                const glm::vec3 tint{glm::mix(0.88f, 1.10f, nextFloat01()), glm::mix(0.90f, 1.10f, nextFloat01()),
                                     glm::mix(0.88f, 1.08f, nextFloat01())};
                batches[id].push_back(PropInstance{
                    .position = pos,
                    .yawRad = yawRad,
                    .scale = scale,
                    .tint = tint,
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
        const bool isGroundFlora{id.find("grass") != std::string::npos || id.find("flower") != std::string::npos ||
                                 id.find("fern") != std::string::npos || id.find("towel") != std::string::npos};
        const bool smallProp{isGroundFlora || id.find("lounger") != std::string::npos ||
                             id.find("umbrella") != std::string::npos || id.find("shrub") != std::string::npos};
        const float maxDist{isGroundFlora ? 185.0f : (smallProp ? 290.0f : 0.0f)};
        const bool shadow{!isGroundFlora};
        if (auto r{SpawnInstancedProps(id, targetScene, list, maxDist, shadow)}; !r) {
            BGL_LOG_WARN("Failed spawning instanced prop '{}': {}", id, r.error());
        }
    }
    BGL_LOG_INFO("Populated {} scenery: {} landmarks, {} instanced prop types, {} scene lights.", biome,
                 trackDef.landmarks.size(), batches.size(), targetScene.lights.size());
}

} // namespace racer::render
