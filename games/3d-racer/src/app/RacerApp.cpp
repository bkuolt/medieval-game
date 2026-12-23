/**
 * @file RacerApp.cpp
 * @brief Complete Neon-Masterplan 3D Arcade Racer runtime: Multi-Biome (Beach/Alpine/Canyon), 3 Car Classes,
 *        5 AI Rivals, Ghost, Dual GPU Particle Systems (16k Additive + 6k Alpha), 3-Cascade CSM, SSR, AgX,
 *        WarmCinema, F6/F7/V/H live modes, and --rt opt-in.
 */
#include "app/RacerApp.hpp"
#include "core/Log.hpp"
#include "core/MemoryTracker.hpp"
#include "core/Vfs.hpp"
#include "engine/InputBackend.hpp"
#include "gpu/Context.hpp"
#include "gpu/ShaderManager.hpp"
#include "render/BiomeTerrainHeight.hpp"
#include "render/RacerPaths.hpp"
#include "sim/ConfigLoader.hpp"
#include <SDL2/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>
#include <png.h>
#include <vector>

namespace racer::app {

namespace {

std::filesystem::path ResolveEngineShaderDirectory() {
    namespace fs = std::filesystem;
    for (const fs::path& cand : {fs::path{"engine/src/gpu/shaders"}, fs::path{"../engine/src/gpu/shaders"},
                                 fs::path{"../../engine/src/gpu/shaders"}}) {
        if (fs::exists(cand / "pbr.wgsl")) {
            return cand;
        }
    }
    return fs::path{"engine/src/gpu/shaders"};
}

std::string CarPrefabStemFromModelPath(const std::string& modelPath) {
    const std::string stem{std::filesystem::path{modelPath}.stem().string()};
    return stem.empty() ? std::string{"coupe"} : stem;
}

[[nodiscard]] float LerpAngleWrapped2Pi(float a, float b, float alpha) noexcept {
    constexpr float kTwoPi{glm::two_pi<float>()};
    constexpr float kPi{glm::pi<float>()};
    float d{b - a};
    if (d > kPi) {
        d -= kTwoPi;
    } else if (d < -kPi) {
        d += kTwoPi;
    }
    float out{std::fmod(a + d * alpha, kTwoPi)};
    if (out < 0.0f) {
        out += kTwoPi;
    }
    return out;
}

[[nodiscard]] sim::ArcadeCarState InterpolateCarState(const sim::ArcadeCarState& prev, const sim::ArcadeCarState& curr,
                                                      float alpha, float trackLen) noexcept {
    sim::ArcadeCarState vis{curr};
    vis.worldPos = glm::mix(prev.worldPos, curr.worldPos, alpha);
    vis.groundRot = glm::slerp(prev.groundRot, curr.groundRot, alpha);
    vis.chassisRot = glm::slerp(prev.chassisRot, curr.chassisRot, alpha);
    vis.trackGroundY = glm::mix(prev.trackGroundY, curr.trackGroundY, alpha);
    vis.carY = glm::mix(prev.carY, curr.carY, alpha);
    vis.chassisHeaveM = glm::mix(prev.chassisHeaveM, curr.chassisHeaveM, alpha);
    vis.chassisPitchRad = glm::mix(prev.chassisPitchRad, curr.chassisPitchRad, alpha);
    vis.chassisRollRad = glm::mix(prev.chassisRollRad, curr.chassisRollRad, alpha);
    vis.airPitchRad = glm::mix(prev.airPitchRad, curr.airPitchRad, alpha);
    vis.yawRad = sim::ArcadeCar::WrapAnglePi(prev.yawRad + sim::ArcadeCar::WrapAnglePi(curr.yawRad - prev.yawRad) * alpha);
    vis.velAngleRad =
        sim::ArcadeCar::WrapAnglePi(prev.velAngleRad + sim::ArcadeCar::WrapAnglePi(curr.velAngleRad - prev.velAngleRad) * alpha);
    vis.slipAngleDeg = glm::mix(prev.slipAngleDeg, curr.slipAngleDeg, alpha);
    vis.speedMs = glm::mix(prev.speedMs, curr.speedMs, alpha);
    vis.speedKmh = glm::mix(prev.speedKmh, curr.speedKmh, alpha);
    vis.rpm01 = glm::mix(prev.rpm01, curr.rpm01, alpha);
    vis.frontSteerVisualRad = glm::mix(prev.frontSteerVisualRad, curr.frontSteerVisualRad, alpha);
    vis.activeAeroPitchRad = glm::mix(prev.activeAeroPitchRad, curr.activeAeroPitchRad, alpha);
    vis.brakeHeat01 = glm::mix(prev.brakeHeat01, curr.brakeHeat01, alpha);
    vis.slipstreamStrength = glm::mix(prev.slipstreamStrength, curr.slipstreamStrength, alpha);
    vis.longitudinalG = glm::mix(prev.longitudinalG, curr.longitudinalG, alpha);
    vis.lateralG = glm::mix(prev.lateralG, curr.lateralG, alpha);
    vis.d = glm::mix(prev.d, curr.d, alpha);
    if (trackLen > 1.0f) {
        float ds{curr.s - prev.s};
        if (ds < -trackLen * 0.5f) {
            ds += trackLen;
        } else if (ds > trackLen * 0.5f) {
            ds -= trackLen;
        }
        float interpS{std::fmod(prev.s + ds * alpha, trackLen)};
        if (interpS < 0.0f) {
            interpS += trackLen;
        }
        vis.s = interpS;
    }
    for (size_t i{0}; i < 4u; ++i) {
        vis.wheelSpinRad[i] = LerpAngleWrapped2Pi(prev.wheelSpinRad[i], curr.wheelSpinRad[i], alpha);
        vis.wheelSteerRad[i] = glm::mix(prev.wheelSteerRad[i], curr.wheelSteerRad[i], alpha);
        vis.wheelOffsetY[i] = glm::mix(prev.wheelOffsetY[i], curr.wheelOffsetY[i], alpha);
        vis.wheelCamberRad[i] = glm::mix(prev.wheelCamberRad[i], curr.wheelCamberRad[i], alpha);
    }
    return vis;
}

} // namespace

RacerApp::RacerApp() = default;

RacerApp::~RacerApp() {
    Shutdown();
}

void RacerApp::ApplyTrackLightingPreset(const sim::TrackThemeDef& theme) {
    skybox_.SetForceProcedural(true);
    const bool isNight{timeMode_ == TimeOfDayMode::NightNeon};
    const bool isSunset{timeMode_ == TimeOfDayMode::GoldenSunset};

    glm::vec3 zenith{theme.skyZenith};
    glm::vec3 horizon{theme.skyHorizon};
    glm::vec3 fogCol{theme.fogColor};
    float clouds{isRain_ ? std::min(0.92f, theme.cloudCoverage + 0.42f) : theme.cloudCoverage};
    float sunAzDeg{theme.sunAzimuthDeg};
    float sunElDeg{theme.sunElevationDeg};
    bgl::gpu::EnvironmentPreset envPreset{bgl::gpu::EnvironmentPreset::MediterraneanCourtyard};

    if (isSunset) {
        zenith = {0.14f, 0.16f, 0.44f};
        horizon = {0.98f, 0.56f, 0.28f};
        fogCol = {0.92f, 0.58f, 0.36f};
        sunElDeg = 9.5f;
        envPreset = bgl::gpu::EnvironmentPreset::SunsetStudio;
    } else if (isNight) {
        zenith = {0.02f, 0.04f, 0.12f};
        horizon = {0.07f, 0.12f, 0.26f};
        fogCol = {0.06f, 0.10f, 0.20f};
        sunElDeg = 18.0f;
        envPreset = bgl::gpu::EnvironmentPreset::NightNeon;
    }

    if (isRain_) {
        zenith *= 0.58f;
        horizon = glm::mix(horizon, glm::vec3{0.44f, 0.50f, 0.58f}, 0.55f);
        fogCol = glm::mix(fogCol, glm::vec3{0.42f, 0.48f, 0.56f}, 0.55f);
    }

    skybox_.SetProceduralStyle(zenith, horizon, clouds);

    // NightNeon requires SetTimeOfDay(23.0f) FIRST so solarElevation_ < 0; Day/Sunset MUST reset SetTimeOfDay!
    if (isNight) {
        SetTimeOfDay(23.0f);
    } else {
        SetTimeOfDay(isSunset ? 17.6f : 12.0f);
    }
    SetSunAzimuthElevation(glm::radians(sunAzDeg), glm::radians(sunElDeg));
    const glm::vec3 sunDir{GetSunDirection()};
    skybox_.SetRotation(0.0f);
    pipelineManager_.SetEnvironmentPreset(envPreset, masterScene_.get(), &sunDir);
    skybox_.SetEnvironmentCubemap(pipelineManager_.GetEnvironmentCubemapView(),
                                  pipelineManager_.GetDefaultSampler());
    if (theme.hasOcean) {
        oceanPass_.SetEnvironmentCubemap(pipelineManager_.GetEnvironmentCubemapView(),
                                         pipelineManager_.GetDefaultSampler());
    }

    // 3-Cascade CSM (16 m / 68 m / 320 m) + per-frame car-forward focus region
    SetShadowFocusRadius(0.0f);
    pipelineManager_.GetShadowPass().SetCascadeSplits({16.0f, 68.0f, 320.0f}, true);

    pipelineManager_.SetToneMapOperator(bgl::gpu::ToneMapOperator::AgX);
    pipelineManager_.SetExposure(isNight ? 0.85f : (isSunset ? 0.72f : 0.62f));
    pipelineManager_.SetWeatherMode(isRain_ ? bgl::gpu::WeatherMode::Rain : bgl::gpu::WeatherMode::None);
    pipelineManager_.SetWeatherIntensity(isRain_ ? 0.88f : 0.0f);

    pipelineManager_.SetHorizonFog({
        .color = fogCol,
        .startDistance = isRain_ ? (theme.fogStartM * 0.65f) : std::max(theme.fogStartM, 260.0f),
        .density = isRain_ ? (theme.fogDensity * 1.30f) : (theme.fogDensity * 0.78f),
        .maxBlend = isRain_ ? 0.85f : std::min(theme.fogMaxBlend, 0.74f),
        .heightFadeTop = 36.0f,
        .heightFadeEnabled = (theme.biome != "canyon"),
    });
    pipelineManager_.SetStyleConfig({
        .daytimeEmissiveScale = isNight ? 1.45f : 1.0f,
        .rimLightStrength = 0.0f,
        .foliageWindScale = isRain_ ? 7.5f : 4.5f,
        .shadowFillBoost = 0.0f,
    });

    baseBloomIntensity_ = isNight ? 0.16f : 0.08f;
    auto& pp{pipelineManager_.GetPostProcessPass()};
    pp.SetAutoExposureEnabled(true);
    if (isNight) {
        pp.SetAutoExposureParams(0.12f, 0.65f, 1.85f);
    } else if (isSunset) {
        pp.SetAutoExposureParams(0.16f, 0.52f, 1.40f);
    } else {
        pp.SetAutoExposureParams(0.18f, 0.48f, 1.25f);
    }
    pp.SetFxaaEnabled(true);
    pp.SetSsrEnabled(isRain_);
    pp.SetSsrIntensity(isRain_ ? 0.68f : 0.22f);
    pp.SetColorGradingPreset(bgl::gpu::ColorGradingPreset::Neutral);
    pp.SetFilmGrainIntensity(0.0f);
    pp.SetChromaticAberration(0.0f);
    pp.SetVignetteIntensity(0.06f);
    pp.SetBloomEnabled(true);
    pp.SetBloomThreshold(1.90f);
    pp.SetBloomSoftKnee(0.50f);
    pp.SetBloomScatter(1.35f);
    pp.SetBloomIntensity(baseBloomIntensity_);
    const bool isLow{appConfig_.qualityPreset == QualityPreset::LowWasm};
    const bool isUltra{appConfig_.qualityPreset == QualityPreset::Ultra};
    pp.SetSsaoEnabled(!isLow);
    pp.SetSsaoIntensity(0.90f);
    pp.SetSsaoRadius(0.048f);
    pp.SetLensFlareEnabled(!isLow && !isNight && !isRain_);
    pp.SetLensFlareIntensity(isUltra ? 0.18f : 0.14f);
    pp.SetGodRaysEnabled(!isLow && !isNight && !isRain_);
    pp.SetGodRaysIntensity(isSunset ? 0.28f : 0.16f);
    pp.SetMotionBlurIntensity(0.0f);
    pp.SetRainLensIntensity(isRain_ ? 0.85f : 0.0f);
    pp.SetLightningFlash(0.0f);

    world_.SetWetWeather(isRain_);
}

bgl::core::Result<void> RacerApp::Initialize(const RacerAppConfig& config) {
    appConfig_ = config;
    timeMode_ = config.initialTimeMode;
    isRain_ = config.initialRain;
    bgl::gpu::ShaderManager::Instance().SetShaderDirectory(ResolveEngineShaderDirectory());

    const std::string gameRoot{render::ResolveGamePath(".")};
    bgl::core::Vfs::Instance().Mount("racer://", gameRoot, 10);

    resolvedCarPath_ = render::ResolveGamePath(config.carPath);
    resolvedTrackPath_ = render::ResolveGamePath(config.trackPath);

    auto carCfgRes{sim::ConfigLoader::LoadCarConfig(resolvedCarPath_)};
    if (!carCfgRes) {
        return std::unexpected("Car config error: " + carCfgRes.error());
    }
    auto trackDefRes{sim::ConfigLoader::LoadTrackDef(resolvedTrackPath_)};
    if (!trackDefRes) {
        return std::unexpected("Track config error: " + trackDefRes.error());
    }
    if (config.reverseTrack) {
        sim::ConfigLoader::ReverseTrackDef(*trackDefRes);
    }

    world_.SetGhostDirectory(render::ResolveGamePath("data/ghosts"));
    if (auto worldRes{world_.Initialize(*carCfgRes, *trackDefRes, 3)}; !worldRes) {
        return std::unexpected("RaceWorld init error: " + worldRes.error());
    }
    world_.SetWetWeather(isRain_);

    inputRouter_.LoadConfig(render::ResolveGamePath("data/controls.json"));
    saveManager_ = SaveManager{render::ResolveGamePath("data/records.json")};
    saveManager_.Load();
    hotReload_.Watch(resolvedCarPath_, resolvedTrackPath_);

    bgl::engine::EngineCoreConfig coreCfg{};
    coreCfg.width = config.width;
    coreCfg.height = config.height;
    const uint32_t defaultMsaa{(appConfig_.qualityPreset == QualityPreset::LowWasm ||
                                appConfig_.qualityPreset == QualityPreset::BalancedWebGpu)
                                   ? 1u
                                   : 4u};
    uint32_t chosenMsaa{(config.msaaSamples == 1u || config.msaaSamples == 2u || config.msaaSamples == 4u)
                            ? config.msaaSamples
                            : defaultMsaa};
    if (config.backend == bgl::core::BackendType::WebGpu && chosenMsaa == 2u) {
        chosenMsaa = 1u;
    }
    coreCfg.sampleCount = chosenMsaa;
    coreCfg.windowTitle = "3D Arcade Racer — " + trackDefRes->name;
    coreCfg.backend = config.backend;
    coreCfg.fullscreen = config.fullscreen;
    coreCfg.vsync = config.vsync;
    coreCfg.headless = config.headless;
    coreCfg.enableValidation = config.enableValidation;

    if (auto res{EngineCore::Initialize(coreCfg)}; !res) {
        return res;
    }

    masterScene_ = std::make_shared<bgl::scene::Scene>();
    prefabs_ = std::make_unique<render::RacerPrefabManager>(assetManager_);

    render::RacerHudCallbacks hudCb{
        .onResume = [this]() { paused_ = false; },
        .onRestart = [this]() { ResetRaceSession(); },
        .onQuit = [this]() { RequestClose(); },
        .onTuningChanged =
            [this](const sim::CarConfig& cfg) {
                if (sim::ConfigLoader::ValidateCarConfig(cfg)) {
                    world_.UpdateCarConfig(cfg);
                }
            },
        .onSaveCarConfig = [this](const sim::CarConfig& cfg) { return SaveCarConfigToDisk(cfg); },
        .onSelectTrack = [this](const std::string& path) { SwitchTrack(path); },
        .onSelectCar = [this](const std::string& path) { SwitchCar(path); },
        .onCycleTimeOfDay =
            [this]() {
                timeMode_ = static_cast<TimeOfDayMode>((static_cast<uint8_t>(timeMode_) + 1u) % 3u);
                ApplyTrackLightingPreset(world_.GetTrackDef().theme);
            },
        .onToggleWeather =
            [this]() {
                isRain_ = !isRain_;
                world_.SetDynamicWeather(true);
                world_.SetWetWeather(isRain_);
                ApplyTrackLightingPreset(world_.GetTrackDef().theme);
            },
        .onToggleGhost =
            [this]() {
                const bool next{!world_.IsGhostEnabled()};
                world_.SetGhostEnabled(next);
                hud_.ShowModeToast(next ? "GHOST: ON" : "GHOST: OFF");
            },
        .onCycleGameMode = [this]() { CycleGameMode(); },
        .onCycleAiDifficulty =
            [this]() {
                const uint8_t next{static_cast<uint8_t>((static_cast<uint8_t>(world_.GetAiDifficulty()) + 1u) % 4u)};
                const auto d{static_cast<sim::AiDifficulty>(next)};
                world_.SetAiDifficulty(d);
                static constexpr std::array<const char*, 4> kNames{"AI: EASY", "AI: NORMAL", "AI: PRO", "AI: ACE"};
                hud_.ShowModeToast(kNames[next]);
            },
        .onCycleLivery =
            [this]() {
                playerLiveryIdx_ = static_cast<uint8_t>((playerLiveryIdx_ + 1u) % 6u);
                static constexpr std::array<const char*, 6> kLivNames{
                    "LIVERY: STOCK", "LIVERY: CRIMSON", "LIVERY: EMERALD",
                    "LIVERY: PEARL WHITE", "LIVERY: OBSIDIAN", "LIVERY: SOLAR AMBER"};
                paused_ = false;
                ReloadTrackAssets();
                hud_.ShowModeToast(kLivNames[playerLiveryIdx_]);
            },
        .onToggleUnits =
            [this]() {
                useMph_ = !useMph_;
                hud_.ShowModeToast(useMph_ ? "UNITS: MPH" : "UNITS: KM/H");
            },
        .onCycleColorblind =
            [this]() {
                colorblindMode_ = static_cast<uint8_t>((colorblindMode_ + 1u) % 4u);
                static constexpr std::array<const char*, 4> kCbNames{
                    "PALETTE: NORMAL", "PALETTE: DEUTERANOPIA", "PALETTE: PROTANOPIA", "PALETTE: TRITANOPIA"};
                hud_.ShowModeToast(kCbNames[colorblindMode_]);
            },
        .onToggleReplay =
            [this]() {
                paused_ = false;
                if (!replayActive_ && !replayBuf_.empty()) {
                    replayActive_ = true;
                    replayCursor_ = 0.0f;
                    hud_.ShowModeToast("INSTANT REPLAY: ON");
                } else {
                    replayActive_ = false;
                    chaseCam_.Reset(world_.GetCarState(), world_.GetTrack());
                    hud_.ShowModeToast("INSTANT REPLAY: OFF");
                }
            },
    };
    if (auto hudRes{hud_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetPreferredFormat(), world_.GetCarConfig(),
                                    std::move(hudCb))};
        !hudRes) {
        BGL_LOG_WARN("RacerHud disabled: {}", hudRes.error());
    }
    hud_.SetTrackName(world_.GetTrackDef().name);

    loadStage_ = LoadStage::TrackMesh;
    if (appConfig_.headless) {
        while (loadStage_ != LoadStage::Done) {
            if (auto r{StepLoadingStage()}; !r) {
                return r;
            }
        }
    } else {
        hud_.ShowLoading(world_.GetTrackDef().name, "Building high-poly track...", 0.08f);
    }

    BGL_LOG_INFO("3d_racer initialized (track='{}', car='{}', biome='{}', length={:.1f} m).",
                 world_.GetTrackDef().name, world_.GetCarConfig().name, world_.GetTrackDef().theme.biome,
                 world_.GetTrack().GetTotalLength());
    return {};
}

void RacerApp::SpawnAllVehicles() {
    // Load all 3 car class prefabs
    for (const auto& [id, rel] : std::array<std::pair<std::string_view, std::string_view>, 3>{{
             {"coupe", "assets/models/car/coupe.glb"},
             {"apex_s", "assets/models/car/apex_s.glb"},
             {"phantom_r", "assets/models/car/phantom_r.glb"},
         }}) {
        if (!prefabs_->HasPrefab(id)) {
            if (auto r{prefabs_->LoadPrefab(id, rel)}; !r) {
                BGL_LOG_WARN("Car prefab '{}' failed to load: {}", id, r.error());
            }
        }
    }

    static constexpr std::array<std::optional<glm::vec3>, 6> kLiveryTints{
        std::nullopt,
        glm::vec3{0.82f, 0.14f, 0.16f}, // Crimson
        glm::vec3{0.10f, 0.62f, 0.34f}, // Emerald
        glm::vec3{0.92f, 0.94f, 0.96f}, // Pearl White
        glm::vec3{0.12f, 0.14f, 0.18f}, // Obsidian
        glm::vec3{0.92f, 0.56f, 0.08f}, // Solar Amber
    };
    const auto liveryTint{kLiveryTints[playerLiveryIdx_ % kLiveryTints.size()]};
    const std::string playerStem{CarPrefabStemFromModelPath(world_.GetCarConfig().model)};
    if (auto spawnRes{prefabs_->SpawnPlayerCar(playerStem, *masterScene_, liveryTint)}) {
        carRig_ = std::move(*spawnRes);
    } else if (auto fallbackRes{prefabs_->SpawnPlayerCar("coupe", *masterScene_, liveryTint)}) {
        carRig_ = std::move(*fallbackRes);
    }

    const auto& rivals{world_.GetRivals()};
    for (size_t i{0}; i < rivals.size(); ++i) {
        const std::string rStem{CarPrefabStemFromModelPath(rivals[i].profile.model)};
        if (auto rRes{prefabs_->SpawnRivalCar(rStem, *masterScene_, rivals[i].profile.tint, false)}) {
            rivalRigs_[i] = std::move(*rRes);
        }
    }

    // Reserve dynamic 3-spot rival headlight pool within the 32-light Forward+ budget
    rivalSpotPool_ = {};
    for (size_t i{0}; i < rivalSpotPool_.size(); ++i) {
        if (masterScene_->lights.size() >= 32u) {
            break;
        }
        bgl::scene::PunctualLight spot{};
        spot.name = std::format("RivalPoolSpot_{}", i);
        spot.type = bgl::scene::LightType::Spot;
        spot.color = {0.94f, 0.96f, 1.0f};
        spot.intensity = 0.0f;
        spot.range = 52.0f;
        spot.innerConeAngle = glm::radians(15.0f);
        spot.outerConeAngle = glm::radians(30.0f);
        const int idx{static_cast<int>(masterScene_->lights.size())};
        masterScene_->lights.push_back(spot);
        auto ln{std::make_shared<bgl::scene::SceneNode>()};
        ln->name = spot.name + "_Node";
        ln->isDynamic = true;
        ln->canOcclude = false;
        ln->castsShadow = false;
        ln->lightIndex = idx;
        ln->nodeIndex = static_cast<int>(masterScene_->allNodes.size());
        ln->UpdateLocalTransform();
        ln->UpdateTransforms(glm::mat4{1.0f});
        masterScene_->allNodes.push_back(ln);
        masterScene_->rootNodes.push_back(ln);
        rivalSpotPool_[i] = DynamicSpotSlot{.node = std::move(ln), .lightIndex = idx};
    }

    if (auto gRes{prefabs_->SpawnGhostCar(playerStem, *masterScene_)}) {
        ghostRig_ = std::move(*gRes);
        if (ghostRig_.wrapperRoot) {
            ghostRig_.wrapperRoot->visible = false;
        }
    }
}

bgl::core::Result<void> RacerApp::StepLoadingStage() {
    switch (loadStage_) {
    case LoadStage::TrackMesh: {
        if (auto tpRes{
                trackPass_.Initialize(gpuContext_.GetDevicePtr(), pipelineManager_.GetSceneGlobalsBindGroupLayout(),
                                      gpuContext_.GetSampleCount(), world_.GetTrack(), world_.GetTrackDef().boostPads)};
            !tpRes) {
            return std::unexpected("TrackPass init error: " + tpRes.error());
        }
        if (auto mmRes{minimapPass_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetPreferredFormat(),
                                               world_.GetTrack(), world_.GetTrackDef())};
            !mmRes) {
            BGL_LOG_WARN("MinimapPass disabled: {}", mmRes.error());
        }
        hud_.UpdateLoading(0.26f, "Sculpting biome terrain & ocean...");
        loadStage_ = LoadStage::TerrainAndOcean;
        break;
    }
    case LoadStage::TerrainAndOcean: {
        const auto& theme{world_.GetTrackDef().theme};
        if (auto btRes{terrainPass_.Initialize(gpuContext_.GetDevicePtr(),
                                               pipelineManager_.GetSceneGlobalsBindGroupLayout(),
                                               gpuContext_.GetSampleCount(), world_.GetTrack(), theme.oceanLevelY,
                                               theme.biome)};
            !btRes) {
            return std::unexpected("BeachTerrainPass init error: " + btRes.error());
        }
        if (theme.hasOcean) {
            if (auto ocRes{oceanPass_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetSampleCount(),
                                                 world_.GetTrack(), theme.oceanLevelY, theme.biome)};
                !ocRes) {
                return std::unexpected("OceanPass init error: " + ocRes.error());
            }
            oceanPass_.SetEnvironmentCubemap(pipelineManager_.GetEnvironmentCubemapView(),
                                             pipelineManager_.GetDefaultSampler());
        }
        hud_.UpdateLoading(0.52f, "Spawning vehicles, rivals & scenery...");
        loadStage_ = LoadStage::SceneryProps;
        break;
    }
    case LoadStage::SceneryProps: {
        SpawnAllVehicles();
        prefabs_->PopulateTrackScenery(world_.GetTrackDef(), world_.GetTrack(), *masterScene_, &sceneryAnims_);
        hud_.UpdateLoading(0.76f, "Initializing GPU particles, skidmarks & audio...");
        loadStage_ = LoadStage::AudioAndVfx;
        break;
    }
    case LoadStage::AudioAndVfx: {
        if (auto skRes{skidmarkPass_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetSampleCount())}; !skRes) {
            BGL_LOG_WARN("SkidmarkPass disabled: {}", skRes.error());
        }
        // 32k Additive GPU Streaks + 16k Alpha-Blend GPU Smoke Clouds
        if (auto gpRes{GetGpuParticleSystem().Initialize(gpuContext_.GetDevicePtr(), bgl::gpu::Context::GetHdrFormat(),
                                                         gpuContext_.GetSampleCount(), 32768u, true)};
            !gpRes) {
            BGL_LOG_WARN("Additive GpuParticleSystem disabled: {}", gpRes.error());
        }
        if (auto spRes{gpuSmokeParticles_.Initialize(gpuContext_.GetDevicePtr(), bgl::gpu::Context::GetHdrFormat(),
                                                     gpuContext_.GetSampleCount(), 16384u, false)};
            !spRes) {
            BGL_LOG_WARN("Smoke GpuParticleSystem disabled: {}", spRes.error());
        }
        if (auto wpRes{weatherParticles_.Initialize(gpuContext_.GetDevicePtr(), bgl::gpu::Context::GetHdrFormat(),
                                                    gpuContext_.GetSampleCount(), 4096u, false, true)};
            !wpRes) {
            BGL_LOG_WARN("Weather GpuParticleSystem disabled: {}", wpRes.error());
        }
        vfx_.Initialize();
        if (!appConfig_.headless) {
            (void)audio_.Initialize(soundEngine_, render::ResolveGamePath("assets/audio"));
        }
        hud_.UpdateLoading(0.92f, "Activating race world...");
        loadStage_ = LoadStage::ActivateWorld;
        break;
    }
    case LoadStage::ActivateWorld: {
        ActivateScene(masterScene_, world_.GetTrackDef().id);
        SetQuadtreeBounds({{-1500.0f, -80.0f, -1500.0f}, {1500.0f, 360.0f, 1500.0f}});
        RebuildSpatialIndex();
        // Perf-2: disable unused GpuCuller compute pass while Quadtree CPU culling is active
    SetGpuCullerEnabled(false);

        showBoundingBoxes_ = false;
        showSelectionBoundingBox_ = false;
        pipelineManager_.SetRayTracingEnabled(appConfig_.enableRayTracing);
        GetCamera().SetClipPlanes(0.35f, 2500.0f, 0.35f);
        ApplyTrackLightingPreset(world_.GetTrackDef().theme);

        chaseCam_.Reset(world_.GetCarState(), world_.GetTrack());
        SyncVisualCars(1.0f, elapsedTime_);
        const float floorY{render::EvaluateBiomeTerrainHeight(
            world_.GetCarState().worldPos.x, world_.GetCarState().worldPos.z, world_.GetTrack(),
            world_.GetTrackDef().theme.biome)};
        chaseCam_.Update(GetCamera(), world_.GetCarConfig().camera, world_.GetCarState(), world_.GetSessionState(),
                         world_.GetTrack(), {}, 0.016f, false, floorY);
        SyncCameraAndListener();

        hud_.UpdateLoading(1.0f, "Ready!");
        hud_.HideLoading(appConfig_.headless);
        loadStage_ = LoadStage::Done;
        break;
    }
    case LoadStage::Done:
        break;
    }
    return {};
}

void RacerApp::ResetRaceSession() {
    world_.ResetRace();
    chaseCam_.Reset(world_.GetCarState(), world_.GetTrack());
    hapticMixer_.Reset();
    skidmarkPass_.Clear();
    vfx_.Clear();
    recordSubmittedForFinish_ = false;
    newRecordAchieved_ = false;
    paused_ = false;
    replayActive_ = false;
    photoMode_ = false;
    photoDofMode_ = false;
}

void RacerApp::CycleGameMode() {
    const uint8_t next{static_cast<uint8_t>((static_cast<uint8_t>(world_.GetGameMode()) + 1u) % 5u)};
    const auto mode{static_cast<sim::GameMode>(next)};
    world_.SetGameMode(mode);
    world_.ResetGrandPrix();
    ResetRaceSession();
    const char* name{"MODE: ARCADE RACE"};
    switch (mode) {
    case sim::GameMode::ArcadeRace:
        name = "MODE: ARCADE RACE";
        break;
    case sim::GameMode::TimeTrial:
        name = "MODE: TIME TRIAL";
        break;
    case sim::GameMode::DriftAttack:
        name = "MODE: DRIFT ATTACK";
        break;
    case sim::GameMode::GrandPrix:
        name = "MODE: GRAND PRIX";
        break;
    case sim::GameMode::Eliminator:
        name = "MODE: ELIMINATOR";
        break;
    }
    hud_.ShowModeToast(name);
}

void RacerApp::UpdatePhotoCamera(float rawDt) {
    const auto& car{world_.GetCarState()};
    const float turnSpeed{1.65f * rawDt};
    const Uint8* keys{SDL_GetKeyboardState(nullptr)};
    if (keys[SDL_SCANCODE_LEFT]) photoYaw_ -= turnSpeed;
    if (keys[SDL_SCANCODE_RIGHT]) photoYaw_ += turnSpeed;
    if (keys[SDL_SCANCODE_UP]) photoPitch_ = std::clamp(photoPitch_ + turnSpeed * 0.7f, 0.04f, 1.15f);
    if (keys[SDL_SCANCODE_DOWN]) photoPitch_ = std::clamp(photoPitch_ - turnSpeed * 0.7f, 0.04f, 1.15f);
    if (keys[SDL_SCANCODE_W]) photoDist_ = std::clamp(photoDist_ - 5.0f * rawDt, 2.4f, 24.0f);
    if (keys[SDL_SCANCODE_S]) photoDist_ = std::clamp(photoDist_ + 5.0f * rawDt, 2.4f, 24.0f);
    const float cy{std::cos(photoPitch_)};
    const glm::vec3 offset{std::sin(photoYaw_) * cy * photoDist_, std::sin(photoPitch_) * photoDist_ + 0.75f,
                           std::cos(photoYaw_) * cy * photoDist_};
    glm::vec3 eye{car.worldPos + offset};
    const float floorY{render::EvaluateBiomeTerrainHeight(eye.x, eye.z, world_.GetTrack(),
                                                          world_.GetTrackDef().theme.biome)};
    eye.y = std::max(eye.y, std::max(car.trackGroundY, floorY) + 0.45f);
    GetCamera().SetMode(bgl::core::CameraMode::Fly);
    GetCamera().SetPositionAndTarget(eye, car.worldPos + glm::vec3{0.0f, 0.72f, 0.0f});
    GetCamera().SetRoll(0.0f);
    auto& pp{pipelineManager_.GetPostProcessPass()};
    pp.SetDoFEnabled(true);
    pp.SetDoFFocusDistance(photoDofFocusDist_);
    pp.SetDoFFocusRange(4.8f);
    pp.SetDoFMaxBlur(8.0f);
}

void RacerApp::ReloadTrackAssets() {
    auto trkDef{sim::ConfigLoader::LoadTrackDef(resolvedTrackPath_)};
    if (!trkDef) {
        BGL_LOG_WARN("Track reload failed: {}", trkDef.error());
        return;
    }
    if (!world_.Initialize(world_.GetCarConfig(), *trkDef, 3)) {
        return;
    }
    const auto& theme{world_.GetTrackDef().theme};
    (void)trackPass_.RebuildGeometry(world_.GetTrack(), world_.GetTrackDef().boostPads);
    (void)terrainPass_.RebuildGeometry(world_.GetTrack(), theme.oceanLevelY, theme.biome);
    if (theme.hasOcean) {
        if (!oceanPass_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetSampleCount(), world_.GetTrack(),
                                   theme.oceanLevelY, theme.biome)) {
            BGL_LOG_WARN("OceanPass re-init failed");
        }
    }
    (void)minimapPass_.RebuildGeometry(world_.GetTrack(), world_.GetTrackDef());

    masterScene_ = std::make_shared<bgl::scene::Scene>();
    prefabs_->ResetSceneRegistrations();
    SpawnAllVehicles();
    prefabs_->PopulateTrackScenery(world_.GetTrackDef(), world_.GetTrack(), *masterScene_, &sceneryAnims_);
    ActivateScene(masterScene_, world_.GetTrackDef().id);
    SetQuadtreeBounds({{-1500.0f, -80.0f, -1500.0f}, {1500.0f, 360.0f, 1500.0f}});
    RebuildSpatialIndex();
    // Perf-2: disable unused GpuCuller compute pass while Quadtree CPU culling is active
    SetGpuCullerEnabled(false);
    GetCamera().SetClipPlanes(0.25f, 2500.0f, 0.25f);
    ApplyTrackLightingPreset(theme);
    ResetRaceSession();
    hud_.SetTrackName(world_.GetTrackDef().name);
    BGL_LOG_INFO("Reloaded track '{}' (biome='{}').", world_.GetTrackDef().name, theme.biome);
}

void RacerApp::SwitchTrack(const std::string& newTrackRelPath) {
    resolvedTrackPath_ = render::ResolveGamePath(newTrackRelPath);
    hotReload_.Watch(resolvedCarPath_, resolvedTrackPath_);
    ReloadTrackAssets();
}

void RacerApp::SwitchCar(const std::string& newCarRelPath) {
    resolvedCarPath_ = render::ResolveGamePath(newCarRelPath);
    hotReload_.Watch(resolvedCarPath_, resolvedTrackPath_);
    if (auto carCfg{sim::ConfigLoader::LoadCarConfig(resolvedCarPath_)}) {
        hud_.SetCarConfig(*carCfg);
        world_.UpdateCarConfig(*carCfg);
        ReloadTrackAssets();
    }
}

bool RacerApp::SaveCarConfigToDisk(const sim::CarConfig& cfg) {
    nlohmann::json j = {
        {"id", cfg.id},
        {"name", cfg.name},
        {"model", cfg.model},
        {"physics",
         {
             {"topSpeedNormalKmh", cfg.physics.topSpeedNormalKmh},
             {"topSpeedBoostKmh", cfg.physics.topSpeedBoostKmh},
             {"baseAccelMs2", cfg.physics.baseAccelMs2},
             {"accelCurveExponent", cfg.physics.accelCurveExponent},
             {"brakeDecelMs2", cfg.physics.brakeDecelMs2},
             {"coastDecelMs2", cfg.physics.coastDecelMs2},
             {"gearTopSpeedsKmh", cfg.physics.gearTopSpeedsKmh},
             {"gearDownHysteresisKmh", cfg.physics.gearDownHysteresisKmh},
             {"carHalfWidthM", cfg.physics.carHalfWidthM},
             {"wheelRadiusM", cfg.physics.wheelRadiusM},
             {"massKg", cfg.physics.massKg},
             {"yawInertiaKgM2", cfg.physics.yawInertiaKgM2},
             {"wheelbaseM", cfg.physics.wheelbaseM},
             {"trackWidthM", cfg.physics.trackWidthM},
             {"cgHeightM", cfg.physics.cgHeightM},
             {"frontWeightBias", cfg.physics.frontWeightBias},
             {"dragAreaCdA", cfg.physics.dragAreaCdA},
             {"downforceAreaClA", cfg.physics.downforceAreaClA},
             {"peakEngineTorqueNm", cfg.physics.peakEngineTorqueNm},
             {"gearRatios", cfg.physics.gearRatios},
             {"finalDriveRatio", cfg.physics.finalDriveRatio},
             {"tireGripMu", cfg.physics.tireGripMu},
             {"corneringStiffnessNPerRad", cfg.physics.corneringStiffnessNPerRad},
             {"brakeBiasFront", cfg.physics.brakeBiasFront},
         }},
        {"drift",
         {
             {"minEntryKmh", cfg.drift.minEntryKmh},
             {"abortSpeedKmh", cfg.drift.abortSpeedKmh},
             {"minSteerToInitiate", cfg.drift.minSteerToInitiate},
             {"initiationDurationSec", cfg.drift.initiationDurationSec},
             {"minAngleDeg", cfg.drift.minAngleDeg},
             {"maxAngleDeg", cfg.drift.maxAngleDeg},
             {"speedRetention", cfg.drift.speedRetention},
             {"switchWindowSec", cfg.drift.switchWindowSec},
             {"maxComboMultiplier", cfg.drift.maxComboMultiplier},
             {"exitBoostTiersSec", cfg.drift.exitBoostTiersSec},
             {"exitBoostSpeedKmh", cfg.drift.exitBoostSpeedKmh},
             {"exitBoostDurationSec", cfg.drift.exitBoostDurationSec},
         }},
        {"boost",
         {
             {"minActivationPercent", cfg.boost.minActivationPercent},
             {"drainPerSec", cfg.boost.drainPerSec},
             {"driftChargeBasePerSec", cfg.boost.driftChargeBasePerSec},
             {"closeWallDistM", cfg.boost.closeWallDistM},
             {"closeWallChargeBonus", cfg.boost.closeWallChargeBonus},
             {"curbChargeBonus", cfg.boost.curbChargeBonus},
             {"padChargePercent", cfg.boost.padChargePercent},
             {"startBoostImpulseKmh", cfg.boost.startBoostImpulseKmh},
         }},
        {"wallSlide",
         {
             {"softImpactMaxDeg", cfg.wallSlide.softImpactMaxDeg},
             {"softSpeedLossPerSec", cfg.wallSlide.softSpeedLossPerSec},
             {"hardImpactSpeedMult", cfg.wallSlide.hardImpactSpeedMult},
             {"respawnStuckSec", cfg.wallSlide.respawnStuckSec},
         }},
        {"camera",
         {
             {"chaseDistM", cfg.camera.chaseDistM},
             {"chaseHeightM", cfg.camera.chaseHeightM},
             {"lookAheadM", cfg.camera.lookAheadM},
             {"lookHeightM", cfg.camera.lookHeightM},
             {"fovBaseDeg", cfg.camera.fovBaseDeg},
             {"fovTopSpeedAddDeg", cfg.camera.fovTopSpeedAddDeg},
             {"fovBoostAddDeg", cfg.camera.fovBoostAddDeg},
             {"maxRollDeg", cfg.camera.maxRollDeg},
         }},
    };

    std::filesystem::path tmp{resolvedCarPath_};
    tmp += ".tmp";
    {
        std::ofstream ofs{tmp, std::ios::trunc};
        if (!ofs.is_open()) {
            return false;
        }
        ofs << j.dump(2) << '\n';
        ofs.flush();
        if (!ofs.good()) {
            return false;
        }
    }
    std::error_code ec{};
    std::filesystem::rename(tmp, resolvedCarPath_, ec);
    return !ec;
}

void RacerApp::PumpEventsAndInput(float rawDt) {
    if (appConfig_.headless) {
        return;
    }

    bgl::engine::BeginInputFrame();
    SDL_Event ev{};
    while (SDL_PollEvent(&ev)) {
        bgl::engine::FeedSdlEvent(ev);
        if (hud_.IsReady()) {
            bgl::engine::FeedUiSdlEvent(ev, uiInput_);
        }
        switch (ev.type) {
        case SDL_QUIT:
            RequestClose();
            break;
        case SDL_WINDOWEVENT:
            if ((ev.window.event == SDL_WINDOWEVENT_RESIZED || ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) &&
                ev.window.data1 > 0 && ev.window.data2 > 0) {
                gpuContext_.Resize(static_cast<uint32_t>(ev.window.data1), static_cast<uint32_t>(ev.window.data2));
                pipelineManager_.GetPostProcessPass().InvalidateBindGroup();
            } else if ((ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
                        ev.window.event == SDL_WINDOWEVENT_MINIMIZED) &&
                       appConfig_.pauseOnFocusLost) {
                inputRouter_.ResetTransientInput();
                paused_ = true;
            }
            break;
        case SDL_KEYDOWN:
            if (ev.key.repeat == 0) {
                if (ev.key.keysym.sym == SDLK_ESCAPE) {
                    RequestClose();
                } else if (ev.key.keysym.sym == SDLK_F3 || ev.key.keysym.sym == SDLK_F11) {
                    showTelemetry_ = !showTelemetry_;
                    if (ev.key.keysym.sym == SDLK_F11) {
                        hud_.ShowModeToast(showTelemetry_ ? "GPU PROFILER [F11]: ON" : "GPU PROFILER [F11]: OFF");
                    }
                } else if (ev.key.keysym.sym == SDLK_F4) {
                    showTuning_ = !showTuning_;
                } else if (ev.key.keysym.sym == SDLK_F5 && loadStage_ == LoadStage::Done) {
                    if (auto carCfg{sim::ConfigLoader::LoadCarConfig(resolvedCarPath_)}) {
                        hud_.SetCarConfig(*carCfg);
                        world_.UpdateCarConfig(*carCfg);
                    }
                    ReloadTrackAssets();
                } else if (ev.key.keysym.sym == SDLK_F6 && loadStage_ == LoadStage::Done) {
                    timeMode_ = static_cast<TimeOfDayMode>((static_cast<uint8_t>(timeMode_) + 1u) % 3u);
                    ApplyTrackLightingPreset(world_.GetTrackDef().theme);
                    const char* lbl{(timeMode_ == TimeOfDayMode::Day)
                                        ? "TIME: DAY"
                                        : ((timeMode_ == TimeOfDayMode::GoldenSunset) ? "TIME: GOLDEN SUNSET"
                                                                                      : "TIME: NIGHT NEON")};
                    hud_.ShowModeToast(lbl);
                } else if (ev.key.keysym.sym == SDLK_F7 && loadStage_ == LoadStage::Done) {
                    isRain_ = !isRain_;
                    world_.SetDynamicWeather(true);
                    world_.SetWetWeather(isRain_);
                    ApplyTrackLightingPreset(world_.GetTrackDef().theme);
                    hud_.ShowModeToast(isRain_ ? "WEATHER: RAIN STORM" : "WEATHER: DRYING / CLEAR");
                } else if (ev.key.keysym.sym == SDLK_F8 && loadStage_ == LoadStage::Done) {
                    const bool nextRt{!pipelineManager_.IsRayTracingEnabled()};
                    pipelineManager_.SetRayTracingEnabled(nextRt);
                    hud_.ShowModeToast(nextRt ? "RAY TRACING: ON" : "RAY TRACING: OFF");
                } else if (ev.key.keysym.sym == SDLK_F9 && loadStage_ == LoadStage::Done) {
                    const auto ts{std::chrono::duration_cast<std::chrono::seconds>(
                                      std::chrono::system_clock::now().time_since_epoch())
                                      .count()};
                    const std::string dir{render::ResolveGamePath("bug_reports")};
                    std::error_code ec{};
                    std::filesystem::create_directories(dir, ec);
                    const std::string shotPath{std::format("{}/report_{}.png", dir, ts)};
                    const std::string jsonPath{std::format("{}/report_{}.json", dir, ts)};
                    SaveScreenshotPng(shotPath);
                    nlohmann::json rep{
                        {"track", world_.GetTrackDef().id},
                        {"reverse", world_.GetTrackDef().reverse},
                        {"car", world_.GetCarConfig().name},
                        {"mode", static_cast<int>(world_.GetGameMode())},
                        {"timeMode", static_cast<int>(timeMode_)},
                        {"isRain", isRain_},
                        {"wetness", world_.GetWeatherWetness()},
                        {"fps", smoothedFps_},
                        {"speedKmh", world_.GetCarState().speedKmh},
                        {"position", world_.GetSessionState().racePosition},
                        {"lap", world_.GetSessionState().currentLap},
                        {"s", world_.GetCarState().s},
                        {"d", world_.GetCarState().d},
                    };
                    if (std::ofstream ofs{jsonPath}; ofs.is_open()) {
                        ofs << rep.dump(2);
                    }
                    hud_.ShowModeToast("BUG REPORT SAVED [F9]");
                } else if (ev.key.keysym.sym == SDLK_v && loadStage_ == LoadStage::Done) {
                    chaseCam_.CycleMode();
                    hud_.ShowModeToast(std::format("CAM: {}", chaseCam_.GetModeName()));
                } else if (ev.key.keysym.sym == SDLK_u && loadStage_ == LoadStage::Done) {
                    useMph_ = !useMph_;
                    hud_.ShowModeToast(useMph_ ? "UNITS: MPH" : "UNITS: KM/H");
                } else if (ev.key.keysym.sym == SDLK_c && loadStage_ == LoadStage::Done) {
                    colorblindMode_ = static_cast<uint8_t>((colorblindMode_ + 1u) % 4u);
                    static constexpr std::array<const char*, 4> kCbNames{
                        "PALETTE: NORMAL", "PALETTE: DEUTERANOPIA", "PALETTE: PROTANOPIA", "PALETTE: TRITANOPIA"};
                    hud_.ShowModeToast(kCbNames[colorblindMode_]);
                } else if (ev.key.keysym.sym == SDLK_l && loadStage_ == LoadStage::Done) {
                    playerLiveryIdx_ = static_cast<uint8_t>((playerLiveryIdx_ + 1u) % 6u);
                    static constexpr std::array<const char*, 6> kLivNames{
                        "LIVERY: STOCK", "LIVERY: CRIMSON", "LIVERY: EMERALD",
                        "LIVERY: PEARL WHITE", "LIVERY: OBSIDIAN", "LIVERY: SOLAR AMBER"};
                    ReloadTrackAssets();
                    hud_.ShowModeToast(kLivNames[playerLiveryIdx_]);
                } else if (ev.key.keysym.sym == SDLK_i && loadStage_ == LoadStage::Done) {
                    if (!replayActive_ && !replayBuf_.empty()) {
                        replayActive_ = true;
                        replayCursor_ = 0.0f;
                        hud_.ShowModeToast("INSTANT REPLAY: ON");
                    } else if (replayActive_) {
                        replayActive_ = false;
                        chaseCam_.Reset(world_.GetCarState(), world_.GetTrack());
                        hud_.ShowModeToast("INSTANT REPLAY: OFF");
                    }
                } else if (ev.key.keysym.sym == SDLK_m && loadStage_ == LoadStage::Done) {
                    audio_.SetMusicMuted(!audio_.IsMusicMuted());
                    hud_.ShowModeToast(audio_.IsMusicMuted() ? "MUSIC: OFF" : "MUSIC: ON");
                } else if (ev.key.keysym.sym == SDLK_h && loadStage_ == LoadStage::Done) {
                    photoMode_ = !photoMode_;
                    photoDofMode_ = photoMode_;
                    if (photoMode_) {
                        photoYaw_ = world_.GetCarState().yawRad + 0.65f;
                        photoPitch_ = 0.20f;
                        photoDist_ = 6.2f;
                        photoDofFocusDist_ = 6.2f;
                        hud_.ShowModeToast("PHOTO MODE: ON");
                    } else {
                        hud_.ShowModeToast("PHOTO MODE: OFF");
                    }
                } else if (photoMode_ && ev.key.keysym.sym == SDLK_LEFTBRACKET) {
                    photoDofFocusDist_ = std::max(1.5f, photoDofFocusDist_ - 1.0f);
                } else if (photoMode_ && ev.key.keysym.sym == SDLK_RIGHTBRACKET) {
                    photoDofFocusDist_ = std::min(60.0f, photoDofFocusDist_ + 1.0f);
                } else if (photoMode_ && ev.key.keysym.sym == SDLK_g) {
                    pipelineManager_.GetPostProcessPass().CycleColorGradingPreset();
                    hud_.ShowModeToast(bgl::gpu::PostProcessPass::GetColorGradingPresetName(
                        pipelineManager_.GetPostProcessPass().GetColorGradingPreset()));
                } else if (photoMode_ && ev.key.keysym.sym == SDLK_F12) {
                    const auto ts{std::chrono::duration_cast<std::chrono::seconds>(
                                      std::chrono::system_clock::now().time_since_epoch())
                                      .count()};
                    SaveScreenshotPng(
                        render::ResolveGamePath(std::format("screenshots/photo_{}.png", ts)));
                    hud_.ShowModeToast("PHOTO SAVED!");
                }
            }
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (photoMode_ && ev.button.button == SDL_BUTTON_LEFT) {
                photoDragging_ = true;
            }
            break;
        case SDL_MOUSEBUTTONUP:
            if (ev.button.button == SDL_BUTTON_LEFT) {
                photoDragging_ = false;
            }
            break;
        case SDL_MOUSEMOTION:
            if (photoMode_ && photoDragging_) {
                photoYaw_ -= static_cast<float>(ev.motion.xrel) * 0.008f;
                photoPitch_ = std::clamp(photoPitch_ + static_cast<float>(ev.motion.yrel) * 0.006f, 0.04f, 1.15f);
            }
            break;
        case SDL_MOUSEWHEEL:
            if (photoMode_) {
                photoDist_ = std::clamp(photoDist_ - static_cast<float>(ev.wheel.y) * 0.85f, 2.4f, 24.0f);
            }
            break;
        default:
            break;
        }
    }
    bgl::engine::SyncKeyboardState();
    gamepad_.Update(rawDt);
    inputRouter_.LatchFrameInputs(rawDt, gamepad_, hud_.WantsKeyboard());

    if (loadStage_ == LoadStage::Done) {
        if (inputRouter_.ConsumePausePressed()) {
            paused_ = !paused_;
        }
        if (inputRouter_.ConsumeRestartPressed()) {
            ResetRaceSession();
        }
    }
}

void RacerApp::SyncVisualCars(float alpha, float animTimeSec) {
    if (!masterScene_) {
        return;
    }
    const bool isNight{timeMode_ == TimeOfDayMode::NightNeon};
    const float trackLen{world_.GetTrack().GetTotalLength()};

    auto syncOne = [&](render::CarVisualRig& rig, const sim::ArcadeCarState& vis) {
        if (!rig.wrapperRoot) {
            return;
        }
        prefabs_->SyncCarPose(*masterScene_, rig, vis.worldPos, vis.groundRot, vis.chassisHeaveM, vis.chassisPitchRad,
                              vis.chassisRollRad, vis.wheelSpinRad, vis.wheelSteerRad, vis.wheelOffsetY,
                              vis.wheelCamberRad, vis.isBraking, isNight, vis.activeAeroPitchRad, vis.brakeHeat01,
                              vis.frontSteerVisualRad, isRain_, animTimeSec, vis.rpm01);
    };

    const sim::ArcadeCarState visPlayer{
        InterpolateCarState(world_.GetPrevCarState(), world_.GetCarState(), alpha, trackLen)};
    syncOne(carRig_, visPlayer);

    const auto& rivals{world_.GetRivals()};
    const glm::vec3 playerPos{visPlayer.worldPos};
    std::array<std::pair<float, size_t>, sim::AiRivalController::kNumRivals> rivalOrder{};
    for (size_t i{0}; i < rivals.size(); ++i) {
        const sim::ArcadeCarState visRival{
            InterpolateCarState(rivals[i].prevState, rivals[i].car.GetState(), alpha, trackLen)};
        syncOne(rivalRigs_[i], visRival);
        rivalOrder[i] = {glm::length(visRival.worldPos - playerPos), i};
    }
    std::sort(rivalOrder.begin(), rivalOrder.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    const bool showRivalLights{(isNight || isRain_) && world_.GetGameMode() != sim::GameMode::TimeTrial &&
                               world_.GetGameMode() != sim::GameMode::DriftAttack};
    const float rivalLightInt{isNight ? 20.0f : (isRain_ ? 10.0f : 0.0f)};
    for (size_t slot{0}; slot < rivalSpotPool_.size(); ++slot) {
        const auto& pool{rivalSpotPool_[slot]};
        if (!pool.node || pool.lightIndex < 0 ||
            static_cast<size_t>(pool.lightIndex) >= masterScene_->lights.size()) {
            continue;
        }
        auto& light{masterScene_->lights[static_cast<size_t>(pool.lightIndex)]};
        if (!showRivalLights || slot >= rivals.size()) {
            light.intensity = 0.0f;
            continue;
        }
        const auto& rs{rivals[rivalOrder[slot].second].car.GetState()};
        const glm::vec3 rFwd{std::sin(rs.yawRad), 0.0f, -std::cos(rs.yawRad)};
        pool.node->translation = rs.worldPos + rFwd * 2.25f + glm::vec3{0.0f, 0.72f, 0.0f};
        pool.node->rotation = glm::angleAxis(rs.yawRad, glm::vec3{0.0f, 1.0f, 0.0f}) *
                              glm::angleAxis(glm::radians(-6.0f), glm::vec3{1.0f, 0.0f, 0.0f});
        pool.node->UpdateLocalTransform();
        pool.node->UpdateTransforms(glm::mat4{1.0f});
        light.intensity = rivalLightInt;
    }

    if (ghostRig_.wrapperRoot) {
        const auto ghostPose{world_.GetCurrentGhostPose()};
        if (ghostPose.has_value()) {
            prefabs_->SyncGhostPose(*masterScene_, ghostRig_, ghostPose->pos, ghostPose->yawRad, ghostPose->pitchRad,
                                    ghostPose->rollRad, true);
        } else {
            prefabs_->SyncGhostPose(*masterScene_, ghostRig_, glm::vec3{0.0f}, 0.0f, 0.0f, 0.0f, false);
        }
    }
}

void RacerApp::AnimateScenery(float animTimeSec) {
    if (!masterScene_) {
        return;
    }
    const float t{animTimeSec};
    if (prefabs_) {
        prefabs_->UpdateStartLights(*masterScene_, sceneryAnims_, world_.GetSessionState());
    }

    // Rotating Lighthouse SpotLight (0.75 rad/s)
    if (sceneryAnims_.lighthouseSpotNode) {
        const float ang{t * 0.75f};
        sceneryAnims_.lighthouseSpotNode->rotation =
            glm::angleAxis(ang, glm::vec3{0.0f, 1.0f, 0.0f}) *
            glm::angleAxis(glm::radians(-10.0f), glm::vec3{1.0f, 0.0f, 0.0f});
        sceneryAnims_.lighthouseSpotNode->UpdateLocalTransform();
        sceneryAnims_.lighthouseSpotNode->UpdateTransforms(glm::mat4{1.0f});
    }

    // Bobbing sailboats / yachts / buoys on ocean swell
    for (auto& op : sceneryAnims_.oceanProps) {
        if (!op.node) continue;
        const float bobY{std::sin(t * 1.45f + op.phase) * 0.22f};
        const float roll{std::cos(t * 1.15f + op.phase) * 0.055f};
        op.node->translation = op.basePos + glm::vec3{0.0f, bobY, 0.0f};
        op.node->rotation = glm::angleAxis(op.baseYaw, glm::vec3{0.0f, 1.0f, 0.0f}) *
                            glm::angleAxis(roll, glm::vec3{0.0f, 0.0f, 1.0f});
        op.node->UpdateLocalTransform();
        op.node->UpdateTransforms(glm::mat4{1.0f});
    }

    // Circling coastal seagulls / alpine hawks with wing flapping
    for (auto& b : sceneryAnims_.flyingBirds) {
        if (!b.node) continue;
        const float ang{t * 0.42f + b.phase};
        const float rad{26.0f};
        b.node->translation = b.basePos + glm::vec3{std::cos(ang) * rad, std::sin(t * 1.8f + b.phase) * 1.6f,
                                                    std::sin(ang) * rad};
        b.node->rotation = glm::angleAxis(-ang, glm::vec3{0.0f, 1.0f, 0.0f});
        const float flap{std::sin(t * 7.2f + b.phase) * 0.42f};
        if (b.wingL) {
            b.wingL->rotation = glm::angleAxis(flap, glm::vec3{0.0f, 0.0f, 1.0f});
            b.wingL->UpdateLocalTransform();
        }
        if (b.wingR) {
            b.wingR->rotation = glm::angleAxis(-flap, glm::vec3{0.0f, 0.0f, 1.0f});
            b.wingR->UpdateLocalTransform();
        }
        b.node->UpdateLocalTransform();
        b.node->UpdateTransforms(glm::mat4{1.0f});
    }

    // Rotating Ferris Wheel skyline landmark
    for (auto& rp : sceneryAnims_.rotatingProps) {
        if (!rp.rotor) continue;
        rp.rotor->rotation = glm::angleAxis(t * 0.16f + rp.phase, glm::vec3{0.0f, 0.0f, 1.0f});
        rp.rotor->UpdateLocalTransform();
        if (rp.node) {
            rp.node->UpdateTransforms(glm::mat4{1.0f});
        }
    }

    // Broadcast quadcopter drones orbiting gently with spinning rotors
    for (auto& dr : sceneryAnims_.drones) {
        if (!dr.node) continue;
        const float ang{t * 0.55f + dr.phase};
        dr.node->translation =
            dr.basePos + glm::vec3{std::cos(ang) * 8.5f, std::sin(t * 1.9f + dr.phase) * 1.1f, std::sin(ang) * 6.0f};
        dr.node->rotation = glm::angleAxis(-ang + 1.57f, glm::vec3{0.0f, 1.0f, 0.0f}) *
                            glm::angleAxis(0.08f, glm::vec3{1.0f, 0.0f, 0.0f});
        const float spin{t * 28.0f + dr.phase};
        for (size_t ri{0}; ri < dr.droneRotors.size(); ++ri) {
            if (dr.droneRotors[ri]) {
                const float dir{(ri % 2u == 0u) ? 1.0f : -1.0f};
                dr.droneRotors[ri]->rotation = glm::angleAxis(spin * dir, glm::vec3{0.0f, 1.0f, 0.0f});
                dr.droneRotors[ri]->UpdateLocalTransform();
            }
        }
        dr.node->UpdateLocalTransform();
        dr.node->UpdateTransforms(glm::mat4{1.0f});
    }

    // Rolling canyon tumbleweeds (smooth closed figure-8/ellipse path with natural rolling bounce)
    for (auto& tw : sceneryAnims_.tumbleweeds) {
        if (!tw.node) continue;
        const float a{t * 0.48f + tw.phase};
        const float offX{std::sin(a) * 14.0f};
        const float offZ{std::sin(a * 2.0f) * 3.8f};
        const float rollSpeed{std::abs(std::cos(a))};
        tw.node->translation =
            tw.basePos + glm::vec3{offX, std::abs(std::sin(t * 4.5f + tw.phase)) * 0.24f * rollSpeed, offZ};
        tw.node->rotation = glm::angleAxis(-std::sin(a) * 14.0f, glm::vec3{0.0f, 0.0f, 1.0f});
        tw.node->UpdateLocalTransform();
        tw.node->UpdateTransforms(glm::mat4{1.0f});
    }
}

void RacerApp::OnBeforeGpuSimulate(bgl::rhi::CommandEncoder& encoder, float dt) {
    if (paused_ || photoMode_) {
        return;
    }
    const auto& cs{world_.GetCarState()};
    const glm::vec3 carFwd{std::sin(cs.yawRad), 0.0f, -std::cos(cs.yawRad)};
    const glm::vec3 carVel{carFwd * cs.speedMs};
    const bool isNight{timeMode_ == TimeOfDayMode::NightNeon};
    const glm::vec3 sunDir{GetSunDirection()};
    const glm::vec3 sunCol{isNight ? glm::vec3{0.22f, 0.30f, 0.50f} : glm::vec3{1.0f, 0.95f, 0.86f}};
    const glm::vec3 ambCol{isNight ? glm::vec3{0.08f, 0.11f, 0.20f} : glm::vec3{0.34f, 0.44f, 0.58f}};
    const glm::vec4 hlParam{cs.worldPos + carFwd * 2.1f + glm::vec3{0.0f, 0.65f, 0.0f}, isNight ? 1.0f : 0.0f};
    if (GetGpuParticleSystem().IsInitialized()) {
        GetGpuParticleSystem().SetCarWake(cs.worldPos, carVel, cs.speedMs);
        GetGpuParticleSystem().SetParticleLighting(sunDir, isNight ? 0.35f : 1.0f, sunCol, ambCol, hlParam);
    }
    if (gpuSmokeParticles_.IsInitialized()) {
        gpuSmokeParticles_.SetCarWake(cs.worldPos, carVel, cs.speedMs);
        gpuSmokeParticles_.SetParticleLighting(sunDir, isNight ? 0.35f : 1.0f, sunCol, ambCol, hlParam);
        gpuSmokeParticles_.Simulate(encoder, dt);
    }
    if (weatherParticles_.IsInitialized()) {
        const uint32_t wMode{(world_.GetTrackDef().theme.biome == "alpine") ? 2u : 1u};
        const float wInt{world_.GetCarState().inTunnel ? 0.0f : world_.GetWeatherWetness()};
        const glm::vec3 wWind{(wMode == 2u) ? glm::vec3{1.8f, 0.0f, 1.1f} : glm::vec3{-2.4f, 0.0f, -1.6f}};
        weatherParticles_.SimulateWeather(encoder, GetCamera().GetPosition(), dt, wMode, wInt, wWind);
    }
}

int RacerApp::Run() {
    using Clock = std::chrono::steady_clock;
    auto prevTime{Clock::now()};

    constexpr double kFixedDt{1.0 / 120.0};
    constexpr double kMaxFrameDt{0.10};
    constexpr int kMaxSubsteps{8};

    while (IsRunning()) {
        const auto now{Clock::now()};
        const double rawDtUnclamped{appConfig_.headless
                                        ? (1.0 / 60.0)
                                        : std::min(kMaxFrameDt, std::chrono::duration<double>(now - prevTime).count())};
        prevTime = now;
        const float spikeCap{(rawDtUnclamped > smoothedFrameDt_ * 2.5 && !appConfig_.headless)
                                 ? std::min(0.05f, smoothedFrameDt_ * 1.8f)
                                 : static_cast<float>(std::max(rawDtUnclamped, 0.0005))};
        const float dtFloat{std::clamp(spikeCap, 0.0005f, 0.05f)};
        const double rawDt{static_cast<double>(dtFloat)};
        smoothedFrameDt_ = glm::mix(smoothedFrameDt_, dtFloat, 0.08f);
        const float nextAnimTime{elapsedTime_ + dtFloat};

        PumpEventsAndInput(dtFloat);
        if (!IsRunning()) {
            break;
        }

        if (loadStage_ != LoadStage::Done) {
            if (auto r{StepLoadingStage()}; !r) {
                BGL_LOG_ERROR("Staged loading failed: {}", r.error());
                return 1;
            }
            const float instFps{1.0f / std::max(dtFloat, 0.0005f)};
            smoothedFps_ = glm::mix(smoothedFps_, instFps, 0.1f);
            hud_.Update(dtFloat, gpuContext_.GetWidth(), gpuContext_.GetHeight(), uiInput_, world_.GetCarState(),
                        world_.GetSessionState(), {}, glm::mat4{1.0f}, {}, false, false, false, false, nullptr);
            Render();
            continue;
        }

        const auto reloadFlags{hotReload_.Poll(dtFloat)};
        if (reloadFlags.carChanged) {
            if (auto carCfg{sim::ConfigLoader::LoadCarConfig(resolvedCarPath_)}) {
                hud_.SetCarConfig(*carCfg);
                world_.UpdateCarConfig(*carCfg);
            }
        }
        if (reloadFlags.trackChanged) {
            ReloadTrackAssets();
        }

        world_.ClearEvents();
        if (photoMode_ && !paused_) {
            UpdatePhotoCamera(dtFloat);
        } else if (!paused_) {
            inputRouter_.SetCurrentSpeedKmh(world_.GetCarState().speedKmh);
            simAccumulator_ += rawDt;
            int substeps{0};
            bool lookBackHeld{false};
            while (simAccumulator_ >= kFixedDt && substeps < kMaxSubsteps) {
                sim::CarControlInput stepIn{inputRouter_.ConsumeSubstepInput(static_cast<float>(kFixedDt))};
                if (appConfig_.headless) {
                    stepIn.throttle = 1.0f;
                }
                lastThrottleInput_ = stepIn.throttle;
                lookBackHeld = stepIn.lookBack;
                world_.Step(static_cast<float>(kFixedDt), stepIn);
                hapticMixer_.Update(gamepad_, world_.GetCarState(), world_.GetLastEvents(),
                                    static_cast<float>(kFixedDt));
                simAccumulator_ -= kFixedDt;
                ++substeps;
            }
            if (substeps == kMaxSubsteps && simAccumulator_ > kFixedDt) {
                simAccumulator_ = 0.0;
            }

            const float alpha{static_cast<float>(std::clamp(simAccumulator_ / kFixedDt, 0.0, 1.0))};
            SyncVisualCars(alpha, nextAnimTime);
            AnimateScenery(nextAnimTime);

            const sim::ArcadeCarState visPlayer{InterpolateCarState(
                world_.GetPrevCarState(), world_.GetCarState(), alpha, world_.GetTrack().GetTotalLength())};
            const auto& car{visPlayer};
            const auto& sess{world_.GetSessionState()};
            if (sess.phase == sim::RacePhase::Finished && !recordSubmittedForFinish_) {
                recordSubmittedForFinish_ = true;
                const double bestLap{std::min({sess.lapTimesSec[0], sess.lapTimesSec[1], sess.lapTimesSec[2]})};
                newRecordAchieved_ = saveManager_.SubmitResult(world_.GetTrackDef().id, sess.totalRaceTimeSec, bestLap,
                                                               car.totalDriftPts);
                if (world_.GetGameMode() == sim::GameMode::GrandPrix) {
                    world_.AdvanceGrandPrixStandings();
                }
            }

            // Focus 3-cascade CSM 15 m ahead of car
            const glm::vec3 carFwd{std::sin(car.yawRad), 0.0f, -std::cos(car.yawRad)};
            pipelineManager_.SetShadowFocusRegion(car.worldPos + carFwd * 15.0f, 28.0f);

            // Skidmarks: all 4 player wheels (trails 0..3) + closest 2 rivals rear wheels (trails 4..7)
            const bool emitRearSkids{!car.isAirborne &&
                                     ((car.driftState == sim::DriftState::ActiveDrift ||
                                       std::abs(car.slipAngleDeg) > 13.0f || car.isBraking) &&
                                      car.speedKmh > 40.0f)};
            const bool emitFrontSkids{!car.isAirborne && (car.isBraking || std::abs(car.slipAngleDeg) > 18.0f) &&
                                      car.speedKmh > 55.0f};
            const float skidAlpha{
                std::clamp(std::abs(car.slipAngleDeg) / 30.0f + (car.isBraking ? 0.5f : 0.0f), 0.25f, 0.92f)};
            const glm::vec3 carRight{std::cos(car.yawRad), 0.0f, std::sin(car.yawRad)};
            const glm::vec3 flPos{carRig_.wheelFL ? glm::vec3{carRig_.wheelFL->worldTransform[3]}
                                                  : (car.worldPos + carFwd * 1.31f - carRight * 0.83f)};
            const glm::vec3 frPos{carRig_.wheelFR ? glm::vec3{carRig_.wheelFR->worldTransform[3]}
                                                  : (car.worldPos + carFwd * 1.31f + carRight * 0.83f)};
            const glm::vec3 rlPos{carRig_.smokeRL ? glm::vec3{carRig_.smokeRL->worldTransform[3]}
                                                  : (car.worldPos - carRight * 0.83f)};
            const glm::vec3 rrPos{carRig_.smokeRR ? glm::vec3{carRig_.smokeRR->worldTransform[3]}
                                                  : (car.worldPos + carRight * 0.83f)};
            skidmarkPass_.EmitWheelTrail(0, {rlPos.x, car.trackGroundY + 0.025f, rlPos.z}, carRight, skidAlpha,
                                         emitRearSkids);
            skidmarkPass_.EmitWheelTrail(1, {rrPos.x, car.trackGroundY + 0.025f, rrPos.z}, carRight, skidAlpha,
                                         emitRearSkids);
            skidmarkPass_.EmitWheelTrail(2, {flPos.x, car.trackGroundY + 0.025f, flPos.z}, carRight, skidAlpha * 0.72f,
                                         emitFrontSkids);
            skidmarkPass_.EmitWheelTrail(3, {frPos.x, car.trackGroundY + 0.025f, frPos.z}, carRight, skidAlpha * 0.72f,
                                         emitFrontSkids);
            const auto& rivalsRef{world_.GetRivals()};
            for (size_t ri{0}; ri < std::min<size_t>(2u, rivalsRef.size()); ++ri) {
                const auto& rs{rivalsRef[ri].car.GetState()};
                const bool rEmit{!rs.isAirborne && rs.speedKmh > 55.0f &&
                                 (std::abs(rs.slipAngleDeg) > 10.0f || rs.isBraking)};
                const glm::vec3 rRight{std::cos(rs.yawRad), 0.0f, std::sin(rs.yawRad)};
                const glm::vec3 rL{rivalRigs_[ri].smokeRL ? glm::vec3{rivalRigs_[ri].smokeRL->worldTransform[3]}
                                                          : (rs.worldPos - rRight * 0.83f)};
                const glm::vec3 rR{rivalRigs_[ri].smokeRR ? glm::vec3{rivalRigs_[ri].smokeRR->worldTransform[3]}
                                                          : (rs.worldPos + rRight * 0.83f)};
                skidmarkPass_.EmitWheelTrail(static_cast<int>(4u + ri * 2u), {rL.x, rs.trackGroundY + 0.025f, rL.z},
                                             rRight, 0.55f, rEmit);
                skidmarkPass_.EmitWheelTrail(static_cast<int>(5u + ri * 2u), {rR.x, rs.trackGroundY + 0.025f, rR.z},
                                             rRight, 0.55f, rEmit);
            }

            // Dynamic Boost Bloom, Chromatic Aberration, Vignette, Radial Motion Blur, Rain Lens, Lightning & DoF
            auto& pp{pipelineManager_.GetPostProcessPass()};
            const float boostActive01{
                (car.boostActive || car.isOverdrive || car.exitBoostTimer > 0.0f || car.boostPadTimer > 0.0f) ? 1.0f
                                                                                                               : 0.0f};
            const bool frameProtection{smoothedFrameDt_ > 0.045f};
            pp.SetBloomIntensity(frameProtection ? (baseBloomIntensity_ * 0.5f)
                                                 : (baseBloomIntensity_ + 0.05f * boostActive01));
            pp.SetChromaticAberration(frameProtection ? 0.0f : (0.15f * boostActive01));
            pp.SetVignetteIntensity(0.06f + 0.22f * boostActive01);
            const float mb01{frameProtection
                                 ? 0.0f
                                 : (std::clamp((car.speedKmh - 150.0f) / 145.0f, 0.0f, 0.65f) + 0.30f * boostActive01)};
            pp.SetMotionBlurIntensity(std::clamp(mb01, 0.0f, 1.0f));
            pp.SetRainLensIntensity(world_.GetWeatherWetness() * 0.85f);

            // Tunnel-IBL / Exposure damping (5.3)
            const bool isNightNow{timeMode_ == TimeOfDayMode::NightNeon};
            pipelineManager_.SetStyleConfig({
                .daytimeEmissiveScale = car.inTunnel ? 1.65f : (isNightNow ? 1.45f : 1.0f),
                .rimLightStrength = 0.0f,
                .foliageWindScale = isRain_ ? 7.5f : 4.5f,
                .shadowFillBoost = car.inTunnel ? -0.18f : 0.0f,
            });

            // Beta-06: Record 20 Hz instant-replay ring buffer (max 400 frames = 20 s)
            if (!replayActive_ && !paused_) {
                replayRecordAccum_ += dtFloat;
                if (replayRecordAccum_ >= 0.05f) {
                    replayRecordAccum_ -= 0.05f;
                    ReplayFrame rf{};
                    rf.player = world_.GetCarState();
                    for (size_t ri{0}; ri < world_.GetRivals().size(); ++ri) {
                        rf.rivals[ri] = world_.GetRivals()[ri].car.GetState();
                    }
                    rf.camPos = GetCamera().GetPosition();
                    rf.camTarget = world_.GetCarState().worldPos + glm::vec3{0.0f, 1.0f, 0.0f};
                    if (replayBuf_.size() < 400u) {
                        replayBuf_.push_back(rf);
                        replayWriteIdx_ = replayBuf_.size() % 400u;
                    } else {
                        replayBuf_[replayWriteIdx_] = rf;
                        replayWriteIdx_ = (replayWriteIdx_ + 1u) % 400u;
                    }
                }
            } else if (replayActive_ && !replayBuf_.empty()) {
                replayCursor_ += dtFloat * 20.0f;
                const size_t n{replayBuf_.size()};
                const size_t idx{
                    (n < 400u) ? (static_cast<size_t>(replayCursor_) % n)
                               : ((replayWriteIdx_ + (static_cast<size_t>(replayCursor_) % n)) % n)};
                const auto& rf{replayBuf_[idx]};
                prefabs_->SyncCarPose(*masterScene_, carRig_, rf.player.worldPos, rf.player.chassisRot,
                                      rf.player.chassisHeaveM, rf.player.chassisPitchRad, rf.player.chassisRollRad,
                                      rf.player.wheelSpinRad, rf.player.wheelSteerRad, rf.player.wheelOffsetY,
                                      rf.player.wheelCamberRad, rf.player.isBraking, isNightNow,
                                      rf.player.activeAeroPitchRad, rf.player.brakeHeat01,
                                      rf.player.frontSteerVisualRad, isRain_, nextAnimTime, rf.player.rpm01);
                for (size_t ri{0}; ri < rivalRigs_.size(); ++ri) {
                    const auto& rv{rf.rivals[ri]};
                    prefabs_->SyncCarPose(*masterScene_, rivalRigs_[ri], rv.worldPos, rv.chassisRot, rv.chassisHeaveM,
                                          rv.chassisPitchRad, rv.chassisRollRad, rv.wheelSpinRad, rv.wheelSteerRad,
                                          rv.wheelOffsetY, rv.wheelCamberRad, rv.isBraking, isNightNow,
                                          rv.activeAeroPitchRad, rv.brakeHeat01, rv.frontSteerVisualRad, isRain_,
                                          nextAnimTime, rv.rpm01);
                }
                GetCamera().SetPositionAndTarget(rf.camPos, rf.camTarget);
            }

            // Periodic Thunderstorm Lightning during Rain + NightNeon
            if (isRain_ && timeMode_ == TimeOfDayMode::NightNeon) {
                lightningTimer_ -= dtFloat;
                if (lightningTimer_ <= 0.0f) {
                    lightningFlash_ = 1.45f;
                    thunderDelayTimer_ = 0.85f;
                    lightningTimer_ = 10.5f + std::fmod(elapsedTime_ * 3.7f, 6.0f);
                }
            }
            if (thunderDelayTimer_ >= 0.0f) {
                thunderDelayTimer_ -= dtFloat;
                if (thunderDelayTimer_ < 0.0f) {
                    audio_.PlayThunder();
                }
            }
            lightningFlash_ *= std::exp(-7.5f * dtFloat);
            if (lightningFlash_ < 0.01f) lightningFlash_ = 0.0f;
            pp.SetLightningFlash(lightningFlash_);

            const bool enableDof{photoDofMode_ || sess.phase == sim::RacePhase::Finished};
            pp.SetDoFEnabled(enableDof);
            if (enableDof) {
                pp.SetDoFFocusDistance(glm::distance(GetCamera().GetPosition(), car.worldPos));
                pp.SetDoFFocusRange(6.5f);
                pp.SetDoFMaxBlur(6.5f);
            }

            const float floorY{render::EvaluateBiomeTerrainHeight(car.worldPos.x, car.worldPos.z, world_.GetTrack(),
                                                                  world_.GetTrackDef().theme.biome)};
            chaseCam_.Update(GetCamera(), world_.GetCarConfig().camera, car, sess, world_.GetTrack(),
                             world_.GetLastEvents(), dtFloat, lookBackHeld, floorY);

            vfx_.UpdateAndEmit(GetGpuParticleSystem(), gpuSmokeParticles_, spriteRenderer_, car, carRig_,
                               world_.GetLastEvents(), isRain_, timeMode_ == TimeOfDayMode::NightNeon,
                               world_.GetTrackDef().theme.biome, sceneryAnims_.waterfallPositions, dtFloat);
        }

        std::array<glm::vec3, sim::AiRivalController::kNumRivals> rivalPositions{};
        std::array<glm::vec3, sim::AiRivalController::kNumRivals> rivalVelocities{};
        for (size_t i{0}; i < world_.GetRivals().size(); ++i) {
            const auto& rs{world_.GetRivals()[i].car.GetState()};
            rivalPositions[i] = rs.worldPos;
            rivalVelocities[i] = glm::vec3{std::sin(rs.yawRad), 0.0f, -std::cos(rs.yawRad)} * rs.speedMs;
        }
        const bool inInteriorCam{chaseCam_.GetMode() == CameraViewMode::HoodCam ||
                                 chaseCam_.GetMode() == CameraViewMode::CockpitCam};
        audio_.Update(world_.GetCarState(), world_.GetSessionState(), world_.GetLastEvents(), lastThrottleInput_,
                      paused_ || photoMode_, isRain_, world_.GetTrackDef().theme.hasOcean, rivalPositions, dtFloat,
                      inInteriorCam, rivalVelocities);
        skybox_.AdvanceCloudTime(dtFloat);
        pipelineManager_.SetWeatherTime(elapsedTime_);
        UpdateSimulation(dtFloat);

        const float instFps{1.0f / std::max(dtFloat, 0.0005f)};
        smoothedFps_ = glm::mix(smoothedFps_, instFps, 0.1f);
        std::string gpuSummary{};
        if (showTelemetry_ && GetGpuFrameProfiler().IsSupported()) {
            const auto& timings{GetGpuFrameProfiler().GetTimings()};
            gpuSummary = std::format("GPU Total: {:.2f} ms", GetGpuFrameProfiler().GetTotalGpuMs());
            for (const auto& t : timings) {
                gpuSummary += std::format("\n  {}: {:.2f} ms", t.label, t.gpuMs);
            }
        } else if (showTelemetry_) {
            gpuSummary = "GPU Timestamps: unsupported";
        }
        const render::RacerHudTelemetry tele{
            .fps = smoothedFps_,
            .visiblePrimitives = static_cast<uint32_t>(pipelineManager_.GetVisiblePrimitiveCount()),
            .occludedPrimitives = static_cast<uint32_t>(pipelineManager_.GetOccludedPrimitiveCount()),
            .trackedHeapBytes = bgl::core::MemoryTracker::Instance().GetResidentRamBytes(),
            .gpuTimingsSummary = std::move(gpuSummary),
        };
        const float aspect{static_cast<float>(gpuContext_.GetWidth()) /
                           std::max(1.0f, static_cast<float>(gpuContext_.GetHeight()))};
        GetCamera().Update(aspect);
        const glm::mat4 viewProj{GetCamera().GetViewProjectionMatrix()};
        const auto bestRec{saveManager_.GetRecord(world_.GetTrackDef().id)};

        // Build compact 3-entry Rival Gap Tower sorted by closeness
        std::vector<render::RacerGapEntry> gapEntries{};
        const auto& rivalsForGap{world_.GetRivals()};
        const float trackLen{std::max(1.0f, world_.GetTrack().GetTotalLength())};
        const float refSpeed{std::max(28.0f, world_.GetCarState().speedMs)};
        std::vector<std::pair<float, render::RacerGapEntry>> gapSortable{};
        gapSortable.reserve(rivalsForGap.size());
        for (const auto& rv : rivalsForGap) {
            float ds{rv.car.GetState().s - world_.GetCarState().s};
            if (ds < -trackLen * 0.5f) ds += trackLen;
            else if (ds > trackLen * 0.5f) ds -= trackLen;
            const float gapSec{std::abs(ds) / refSpeed};
            gapSortable.push_back({gapSec, render::RacerGapEntry{
                                               .name = rv.profile.name,
                                               .gapSec = gapSec,
                                               .ahead = (ds >= 0.0f),
                                               .color = rv.profile.tint,
                                           }});
        }
        std::sort(gapSortable.begin(), gapSortable.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t i{0}; i < std::min<size_t>(3u, gapSortable.size()); ++i) {
            gapEntries.push_back(gapSortable[i].second);
        }

        const auto standings{world_.GetStandings()};
        std::optional<float> liveDeltaSec{};
        if (const auto pbAtS{world_.GetGhostRecorder().SampleTimeAtS(world_.GetCarState().s)}; pbAtS.has_value()) {
            liveDeltaSec = static_cast<float>(world_.GetSessionState().currentLapTimeSec) - *pbAtS;
        }
        const render::RacerHudExtra hudExtra{
            .gaps = gapEntries,
            .standings = standings,
            .liveDeltaSec = liveDeltaSec,
            .gameMode = world_.GetGameMode(),
            .medals = &world_.GetTrackDef().medals,
            .grandPrixPts = world_.GetGrandPrixPoints(),
            .grandPrixRound = world_.GetGrandPrixRound(),
            .photoMode = photoMode_,
            .replayActive = replayActive_,
            .useMph = useMph_,
            .colorblindMode = colorblindMode_,
            .eliminatorTimerSec = world_.GetEliminatorTimerSec(),
            .eliminatorActiveCount = world_.GetEliminatorActiveCount(),
            .playerEliminated = world_.IsPlayerEliminated(),
            .photoGradeName = bgl::gpu::PostProcessPass::GetColorGradingPresetName(
                pipelineManager_.GetPostProcessPass().GetColorGradingPreset()),
        };
        hud_.Update(dtFloat, gpuContext_.GetWidth(), gpuContext_.GetHeight(), uiInput_, world_.GetCarState(),
                    world_.GetSessionState(), world_.GetLastEvents(), viewProj, tele, paused_, showTelemetry_,
                    showTuning_, newRecordAchieved_, &bestRec, hudExtra);

        Render();

        ++frameCount_;
        if (appConfig_.maxFrames > 0 && frameCount_ >= appConfig_.maxFrames) {
            break;
        }
    }

    if (!appConfig_.screenshotPath.empty()) {
        SaveScreenshotPng(appConfig_.screenshotPath);
    }
    return 0;
}

void RacerApp::OnRenderShadow(bgl::rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj) {
    if (loadStage_ == LoadStage::Done) {
        trackPass_.RenderShadow(shadowPass, lightViewProj);
    }
}

void RacerApp::OnRenderOpaque(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView) {
    if (loadStage_ != LoadStage::Done) {
        return;
    }
    const auto& lightVp{pipelineManager_.GetShadowPass().GetLightViewProjMatrix()};
    const auto sceneBg{pipelineManager_.GetSceneGlobalsBindGroup()};
    const bool isNight{timeMode_ == TimeOfDayMode::NightNeon};
    terrainPass_.Render(hdrPass, frameView, sceneBg, lightVp, elapsedTime_);
    trackPass_.Render(hdrPass, frameView, sceneBg, lightVp, elapsedTime_, isNight);
}

void RacerApp::OnRenderTransparent(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView) {
    if (loadStage_ != LoadStage::Done) {
        return;
    }
    if (world_.GetTrackDef().theme.hasOcean) {
        oceanPass_.Render(transparentPass, frameView, sunDir_, sunElevation_, pipelineManager_.GetHorizonFog(),
                          elapsedTime_, isRain_ ? 1.0f : 0.0f);
    }
    // Beta-11: Contact AO dark decals grounding all 6 vehicles onto the road surface
    std::array<render::SkidmarkPass::ContactShadowDesc, 6> contactShadows{};
    size_t csCount{0u};
    {
        const auto& ps{world_.GetCarState()};
        contactShadows[csCount++] = {
            .worldPos = ps.worldPos,
            .yawRad = ps.yawRad,
            .groundY = ps.trackGroundY,
            .heightAboveGroundM = std::max(0.0f, ps.worldPos.y - ps.trackGroundY),
        };
        for (const auto& rv : world_.GetRivals()) {
            if (csCount >= contactShadows.size()) break;
            const auto& rs{rv.car.GetState()};
            contactShadows[csCount++] = {
                .worldPos = rs.worldPos,
                .yawRad = rs.yawRad,
                .groundY = rs.trackGroundY,
                .heightAboveGroundM = std::max(0.0f, rs.worldPos.y - rs.trackGroundY),
            };
        }
    }
    skidmarkPass_.Render(transparentPass, frameView, std::span<const render::SkidmarkPass::ContactShadowDesc>{contactShadows.data(), csCount});

    // Beta-14: Soft warm HDR halos around streetlamps at night
    if (timeMode_ == TimeOfDayMode::NightNeon && !sceneryAnims_.streetlampPositions.empty()) {
        if (!lampHaloTex_) {
            lampHaloTex_ = bgl::core::SpriteTexture::CreateRadialGlow(48, {1.0f, 0.86f, 0.56f, 0.72f}, false);
        }
        for (const auto& lp : sceneryAnims_.streetlampPositions) {
            bgl::core::Billboard halo{};
            halo.texture = lampHaloTex_;
            halo.position = lp;
            halo.size = {2.8f, 2.8f};
            halo.color = {1.8f, 1.4f, 0.9f, 0.48f};
            halo.mode = bgl::core::BillboardMode::Spherical;
            halo.blend = bgl::core::SpriteBlendMode::Additive;
            halo.depthTest = true;
            SubmitBillboard(halo);
        }
    }
    if (gpuSmokeParticles_.IsInitialized()) {
        gpuSmokeParticles_.Render(transparentPass, frameView.viewProj, GetCamera().GetRight(), GetCamera().GetUp());
    }
    if (weatherParticles_.IsInitialized() && !world_.GetCarState().inTunnel && world_.GetWeatherWetness() > 0.01f) {
        weatherParticles_.Render(transparentPass, frameView.viewProj, GetCamera().GetRight(), GetCamera().GetUp());
    }
}

void RacerApp::OnPrepareOverlay() {
    hud_.SetBackdropTextureView(pipelineManager_.GetUiBackdropView());
}

void RacerApp::OnRenderOverlay(bgl::rhi::RenderPassEncoder& swapchainPass) {
    if (loadStage_ == LoadStage::Done && !photoMode_) {
        std::vector<render::MinimapMarker> markers{};
        markers.reserve(sim::AiRivalController::kNumRivals + 1u);
        for (const auto& rival : world_.GetRivals()) {
            const auto& p{rival.car.GetState().worldPos};
            markers.push_back(render::MinimapMarker{
                .worldXZ = {p.x, p.z},
                .color = {rival.profile.tint, 0.96f},
                .radiusM = 8.5f,
            });
        }
        if (const auto gp{world_.GetCurrentGhostPose()}) {
            markers.push_back(render::MinimapMarker{
                .worldXZ = {gp->pos.x, gp->pos.z},
                .color = {0.20f, 0.96f, 1.0f, 0.78f},
                .radiusM = 7.5f,
            });
        }
        const auto& car{world_.GetCarState()};
        const float speedLineInt{
            (car.boostActive || car.boostPadTimer > 0.0f)
                ? 0.92f
                : std::clamp((car.speedKmh - 235.0f) / 60.0f, 0.0f, 0.75f)};
        minimapPass_.Render(swapchainPass, gpuContext_.GetWidth(), gpuContext_.GetHeight(), car, markers, speedLineInt,
                            elapsedTime_);
    }
    hud_.Render(swapchainPass, gpuContext_.GetWidth(), gpuContext_.GetHeight());
}

void RacerApp::SaveScreenshotPng(std::string_view outPath) {
    auto rgbaRes{gpuContext_.ReadbackHeadlessRGBA8()};
    if (!rgbaRes) {
        BGL_LOG_ERROR("Screenshot readback failed: {}", rgbaRes.error());
        return;
    }
    const uint32_t w{gpuContext_.GetWidth()};
    const uint32_t h{gpuContext_.GetHeight()};
    std::filesystem::path p{outPath};
    if (p.has_parent_path()) {
        std::error_code ec{};
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::FILE* fp{std::fopen(p.string().c_str(), "wb")};
    if (!fp) {
        BGL_LOG_ERROR("Cannot open screenshot output '{}'", p.string());
        return;
    }
    png_structp png{png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr)};
    png_infop info{png ? png_create_info_struct(png) : nullptr};
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png)
            png_destroy_write_struct(&png, info ? &info : nullptr);
        std::fclose(fp);
        BGL_LOG_ERROR("libpng failed writing '{}'", p.string());
        return;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, w, h, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                 PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);

    std::vector<png_bytep> rows(h);
    for (uint32_t y{0}; y < h; ++y) {
        rows[y] = reinterpret_cast<png_bytep>(rgbaRes->data() + static_cast<size_t>(y) * w * 4u);
    }
    png_write_image(png, rows.data());
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);
    std::fclose(fp);
    BGL_LOG_INFO("Saved headless screenshot to '{}' ({}x{})", p.string(), w, h);
}

void RacerApp::Shutdown() {
    audio_.Shutdown();
    hud_.Shutdown();
    minimapPass_.Shutdown();
    weatherParticles_.Shutdown();
    gpuSmokeParticles_.Shutdown();
    skidmarkPass_.Shutdown();
    oceanPass_.Shutdown();
    terrainPass_.Shutdown();
    trackPass_.Shutdown();
    if (prefabs_) {
        prefabs_->Clear();
        prefabs_.reset();
    }
    sceneryAnims_.Clear();
    masterScene_.reset();
    EngineCore::Shutdown();
}

} // namespace racer::app
