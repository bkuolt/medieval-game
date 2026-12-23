/**
 * @file RacerPrefabManager.hpp
 * @brief Loads hero vehicle, AI rival, ghost hologram, and multi-biome trackside .glb prefabs with decoupled
 *        chassis/wheel rigs and animated scenery handles.
 */
#ifndef RACER_RENDER_RACERPREFABMANAGER_HPP
#define RACER_RENDER_RACERPREFABMANAGER_HPP

#include "core/Types.hpp"
#include "scene/AssetManager.hpp"
#include "scene/FastGltfLoader.hpp"
#include "scene/Scene.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <array>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace racer::render {

struct PropInstance {
    glm::vec3 position{0.0f};
    float yawRad{0.0f};
    float scale{1.0f};
    glm::vec3 tint{1.0f};
    float windPhase{0.0f};
};

struct CarVisualRig {
    std::shared_ptr<bgl::scene::SceneNode> wrapperRoot{};
    std::shared_ptr<bgl::scene::SceneNode> chassisSprung{};
    std::shared_ptr<bgl::scene::SceneNode> brakelightNode{};
    std::array<std::shared_ptr<bgl::scene::SceneNode>, 4> wheelHubs{};
    std::shared_ptr<bgl::scene::SceneNode> wheelFL{};
    std::shared_ptr<bgl::scene::SceneNode> wheelFR{};
    std::shared_ptr<bgl::scene::SceneNode> wheelRL{};
    std::shared_ptr<bgl::scene::SceneNode> wheelRR{};
    std::shared_ptr<bgl::scene::SceneNode> exhaustL{};
    std::shared_ptr<bgl::scene::SceneNode> exhaustR{};
    std::shared_ptr<bgl::scene::SceneNode> flameL{};
    std::shared_ptr<bgl::scene::SceneNode> flameR{};
    std::shared_ptr<bgl::scene::SceneNode> smokeRL{};
    std::shared_ptr<bgl::scene::SceneNode> smokeRR{};
    std::shared_ptr<bgl::scene::SceneNode> headlightL{};
    std::shared_ptr<bgl::scene::SceneNode> headlightR{};
    std::shared_ptr<bgl::scene::SceneNode> taillightCenter{};
    // Block H2 articulated mechanical nodes
    std::shared_ptr<bgl::scene::SceneNode> aeroWingFlap{};
    std::shared_ptr<bgl::scene::SceneNode> wiperL{};
    std::shared_ptr<bgl::scene::SceneNode> wiperR{};
    std::shared_ptr<bgl::scene::SceneNode> driverWheelRig{};
    std::shared_ptr<bgl::scene::SceneNode> driverHelmet{};
    std::shared_ptr<bgl::scene::SceneNode> coolingFan{};
    std::array<std::shared_ptr<bgl::scene::SceneNode>, 4> suspensionArms{};
    std::array<std::shared_ptr<bgl::scene::SceneNode>, 4> brakeGlows{};

    glm::vec3 chassisBasePos{0.0f};
    glm::quat chassisBaseRot{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat aeroWingBaseRot{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat wiperBaseRotL{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat wiperBaseRotR{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat driverWheelBaseRot{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat driverHelmetBaseRot{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat coolingFanBaseRot{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<glm::quat, 4> suspArmBaseRot{
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
    };
    std::array<glm::vec3, 4> wheelHubBasePos{glm::vec3{0.0f}, glm::vec3{0.0f}, glm::vec3{0.0f}, glm::vec3{0.0f}};
    std::array<glm::quat, 4> wheelHubBaseRot{
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
    };
    std::array<glm::quat, 4> wheelBaseRot{
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
        glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
    };

    int headlightLightIdxL{-1};
    int headlightLightIdxR{-1};
    int taillightLightIdx{-1};

    float wiperPhase{0.0f};
    float wiperAngle{0.0f};
    float prevWiperTime{-1.0f};
};

struct AnimatedPropHandle {
    std::shared_ptr<bgl::scene::SceneNode> node{};
    std::shared_ptr<bgl::scene::SceneNode> wingL{};
    std::shared_ptr<bgl::scene::SceneNode> wingR{};
    std::shared_ptr<bgl::scene::SceneNode> rotor{};
    std::array<std::shared_ptr<bgl::scene::SceneNode>, 4> droneRotors{};
    glm::vec3 basePos{0.0f};
    float baseYaw{0.0f};
    float phase{0.0f};
};

struct SceneryAnimHandles {
    int lighthouseLightIdx{-1};
    std::shared_ptr<bgl::scene::SceneNode> lighthouseSpotNode{};
    glm::vec3 lighthousePos{0.0f};
    std::array<std::shared_ptr<bgl::scene::SceneNode>, 4> startLamps{};
    std::array<std::shared_ptr<bgl::scene::SceneNode>, 4> startLampGreens{};
    std::array<int, 2> startArchLightIndices{-1, -1};
    std::vector<glm::vec3> waterfallPositions{};
    std::vector<glm::vec3> streetlampPositions{};
    std::vector<AnimatedPropHandle> oceanProps{};
    std::vector<AnimatedPropHandle> flyingBirds{};
    std::vector<AnimatedPropHandle> tumbleweeds{};
    std::vector<AnimatedPropHandle> rotatingProps{};
    std::vector<AnimatedPropHandle> drones{};
    void Clear() noexcept {
        lighthouseLightIdx = -1;
        lighthouseSpotNode.reset();
        startLamps = {};
        startLampGreens = {};
        startArchLightIndices = {-1, -1};
        waterfallPositions.clear();
        streetlampPositions.clear();
        oceanProps.clear();
        flyingBirds.clear();
        tumbleweeds.clear();
        rotatingProps.clear();
        drones.clear();
    }
};

class RacerPrefabManager {
public:
    explicit RacerPrefabManager(bgl::scene::AssetManager& assetManager);

    bgl::core::Result<void> LoadPrefab(std::string_view id, std::string_view relativePath);
    [[nodiscard]] bool HasPrefab(std::string_view id) const noexcept;

    bgl::core::Result<CarVisualRig> SpawnPlayerCar(std::string_view prefabId, bgl::scene::Scene& targetScene,
                                                   const std::optional<glm::vec3>& paintTint = std::nullopt);
    bgl::core::Result<CarVisualRig> SpawnRivalCar(std::string_view prefabId, bgl::scene::Scene& targetScene,
                                                  const glm::vec3& tint, bool attachHeadlight);
    bgl::core::Result<CarVisualRig> SpawnGhostCar(std::string_view prefabId, bgl::scene::Scene& targetScene);

    bgl::core::Result<std::shared_ptr<bgl::scene::SceneNode>>
    SpawnStaticLandmark(std::string_view prefabId, bgl::scene::Scene& targetScene, const glm::vec3& worldPos,
                        float yawRad, float scale = 1.0f, float maxRenderDistance = 0.0f, bool markDynamic = false);

    bgl::core::Result<void> SpawnInstancedProps(std::string_view prefabId, bgl::scene::Scene& targetScene,
                                                std::span<const PropInstance> instances, float maxRenderDistance = 0.0f,
                                                bool castsShadow = true);

    void PopulateTrackScenery(const sim::TrackDef& trackDef, const sim::TrackSpline& track,
                              bgl::scene::Scene& targetScene, SceneryAnimHandles* outAnims = nullptr);

    void SyncCarPose(bgl::scene::Scene& targetScene, CarVisualRig& rig, const glm::vec3& pos,
                     const glm::quat& groundRot, float chassisHeaveM, float chassisPitchRad, float chassisRollRad,
                     const std::array<float, 4>& wheelSpinRad, const std::array<float, 4>& wheelSteerRad,
                     const std::array<float, 4>& wheelOffsetY, const std::array<float, 4>& wheelCamberRad,
                     bool isBraking = false, bool isNight = false, float activeAeroPitchRad = 0.0f,
                     float brakeHeat01 = 0.0f, float frontSteerRad = 0.0f, bool isRain = false, float animTimeSec = 0.0f,
                     float rpm01 = 0.0f) noexcept;

    void SyncGhostPose(bgl::scene::Scene& targetScene, CarVisualRig& rig, const glm::vec3& pos, float yawRad,
                       float pitchRad, float rollRad, bool visible) noexcept;

    void UpdateStartLights(bgl::scene::Scene& targetScene, SceneryAnimHandles& anims,
                           const sim::RaceSessionState& session) noexcept;

    void ResetSceneRegistrations() noexcept;
    void Clear() noexcept;

private:
    struct PrefabData {
        std::string resolvedPath{};
        std::shared_ptr<bgl::scene::Scene> sourceScene{};
        bool registered{false};
        std::unordered_map<const bgl::scene::Mesh*, std::shared_ptr<bgl::scene::Mesh>> meshMap{};
    };

    bgl::core::Result<void> RegisterInScene(std::string_view id, bgl::scene::Scene& targetScene);
    bgl::core::Result<CarVisualRig> SpawnCarInternal(std::string_view prefabId, bgl::scene::Scene& targetScene,
                                                     std::string_view wrapperName, bool attachPlayerLights,
                                                     bool attachSingleHeadlight, bool ghostHologram,
                                                     const std::optional<glm::vec3>& paintTint = std::nullopt);
    std::shared_ptr<bgl::scene::SceneNode> CloneSubtree(const PrefabData& data,
                                                        const std::shared_ptr<bgl::scene::SceneNode>& srcNode,
                                                        bgl::scene::Scene& targetScene, bool markDynamic,
                                                        int overrideMatIdx = -1, bool disableShadow = false,
                                                        const std::unordered_map<int, int>* matRemap = nullptr);
    static std::shared_ptr<bgl::scene::SceneNode> FindNode(const std::shared_ptr<bgl::scene::SceneNode>& root,
                                                           std::string_view name);

    bgl::scene::FastGltfLoader loader_;
    std::unordered_map<std::string, PrefabData> prefabs_{};
};

} // namespace racer::render

#endif // RACER_RENDER_RACERPREFABMANAGER_HPP
