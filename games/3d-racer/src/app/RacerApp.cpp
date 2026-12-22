/**
 * @file RacerApp.cpp
 * @brief Complete v0.1 Coral Coast Loop runtime: staged loading, 120 Hz fixed-timestep sim,
 *        TrackPass, BeachTerrainPass, OceanPass, SkidmarkPass, RacerVfx, MinimapPass, RacerHud & RacerAudio.
 */
#include "app/RacerApp.hpp"
#include "core/Log.hpp"
#include "core/MemoryTracker.hpp"
#include "core/Vfs.hpp"
#include "engine/InputBackend.hpp"
#include "gpu/ShaderManager.hpp"
#include "render/BeachTerrainHeight.hpp"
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

} // namespace

RacerApp::RacerApp() = default;

RacerApp::~RacerApp() {
    Shutdown();
}

void RacerApp::ApplyTrackLightingPreset(const sim::TrackThemeDef& theme) {
    skybox_.SetForceProcedural(true);
    skybox_.SetProceduralStyle(theme.skyZenith, theme.skyHorizon, theme.cloudCoverage);

    SetSunAzimuthElevation(glm::radians(theme.sunAzimuthDeg), glm::radians(theme.sunElevationDeg));
    SetShadowFocusRadius(85.0f);

    pipelineManager_.SetToneMapOperator(bgl::gpu::ToneMapOperator::ACES);
    pipelineManager_.SetExposure(0.92f);
    pipelineManager_.SetHorizonFog({
        .color = theme.fogColor,
        .startDistance = theme.fogStartM,
        .density = theme.fogDensity,
        .maxBlend = theme.fogMaxBlend,
        .heightFadeTop = 28.0f,
        .heightFadeEnabled = false,
    });
    pipelineManager_.SetStyleConfig({
        .daytimeEmissiveScale = 1.0f,
        .rimLightStrength = 0.20f,
        .foliageWindScale = 4.5f,
        .shadowFillBoost = 0.14f,
    });

    auto& pp{pipelineManager_.GetPostProcessPass()};
    pp.SetSsrEnabled(false);
    pp.SetFilmGrainIntensity(0.0f);
    pp.SetChromaticAberration(0.0f);
    pp.SetVignetteIntensity(0.06f);
    pp.SetBloomEnabled(true);
    pp.SetBloomThreshold(1.10f);
    pp.SetBloomIntensity(0.45f);
    pp.SetSsaoEnabled(true);
    pp.SetSsaoIntensity(0.45f);
    pp.SetLensFlareEnabled(true);
    pp.SetLensFlareIntensity(0.28f);
    pp.SetGodRaysEnabled(true);
    pp.SetGodRaysIntensity(0.20f);
}

bgl::core::Result<void> RacerApp::Initialize(const RacerAppConfig& config) {
    appConfig_ = config;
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

    if (auto worldRes{world_.Initialize(*carCfgRes, *trackDefRes, 3)}; !worldRes) {
        return std::unexpected("RaceWorld init error: " + worldRes.error());
    }

    inputRouter_.LoadConfig(render::ResolveGamePath("data/controls.json"));
    saveManager_ = SaveManager{render::ResolveGamePath("data/records.json")};
    saveManager_.Load();
    hotReload_.Watch(resolvedCarPath_, resolvedTrackPath_);

    bgl::engine::EngineCoreConfig coreCfg{};
    coreCfg.width = config.width;
    coreCfg.height = config.height;
    coreCfg.sampleCount = 4;
    coreCfg.windowTitle = "3D Arcade Racer — Coral Coast Loop";
    coreCfg.backend = config.backend;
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
        .onTuningChanged =
            [this](const sim::CarConfig& cfg) {
                if (sim::ConfigLoader::ValidateCarConfig(cfg)) {
                    world_.UpdateCarConfig(cfg);
                }
            },
        .onSaveCarConfig = [this](const sim::CarConfig& cfg) { return SaveCarConfigToDisk(cfg); },
    };
    if (auto hudRes{hud_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetPreferredFormat(), world_.GetCarConfig(),
                                    std::move(hudCb))};
        !hudRes) {
        BGL_LOG_WARN("RacerHud disabled: {}", hudRes.error());
    }

    loadStage_ = LoadStage::TrackMesh;
    if (appConfig_.headless) {
        // Headless runs finish all loading stages synchronously so frame 1 is fully rendered
        while (loadStage_ != LoadStage::Done) {
            if (auto r{StepLoadingStage()}; !r) {
                return r;
            }
        }
    } else {
        hud_.ShowLoading("CORAL COAST LOOP", "Building procedural track...", 0.08f);
    }

    BGL_LOG_INFO("3d_racer initialized (track='{}', length={:.1f} m, controls=Arrows/WASD+Gamepad).",
                 world_.GetTrackDef().name, world_.GetTrack().GetTotalLength());
    return {};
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
        hud_.UpdateLoading(0.26f, "Sculpting beach, cliffs & ocean...");
        loadStage_ = LoadStage::TerrainAndOcean;
        break;
    }
    case LoadStage::TerrainAndOcean: {
        const float oceanY{world_.GetTrackDef().theme.oceanLevelY};
        if (auto btRes{terrainPass_.Initialize(gpuContext_.GetDevicePtr(),
                                               pipelineManager_.GetSceneGlobalsBindGroupLayout(),
                                               gpuContext_.GetSampleCount(), world_.GetTrack(), oceanY)};
            !btRes) {
            return std::unexpected("BeachTerrainPass init error: " + btRes.error());
        }
        if (world_.GetTrackDef().theme.hasOcean) {
            if (auto ocRes{oceanPass_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetSampleCount(),
                                                 world_.GetTrack(), oceanY)};
                !ocRes) {
                return std::unexpected("OceanPass init error: " + ocRes.error());
            }
            oceanPass_.SetEnvironmentCubemap(pipelineManager_.GetEnvironmentCubemapView(),
                                             pipelineManager_.GetDefaultSampler());
        }
        hud_.UpdateLoading(0.52f, "Placing palms, lighthouse & beach props...");
        loadStage_ = LoadStage::SceneryProps;
        break;
    }
    case LoadStage::SceneryProps: {
        if (auto carLoad{prefabs_->LoadPrefab("coupe", "assets/models/car/coupe.glb")}; !carLoad) {
            BGL_LOG_WARN("coupe.glb not loaded ({}); continuing without car mesh.", carLoad.error());
        } else if (auto spawnRes{prefabs_->SpawnPlayerCar("coupe", *masterScene_)}; !spawnRes) {
            BGL_LOG_WARN("SpawnPlayerCar failed: {}", spawnRes.error());
        } else {
            carRig_ = std::move(*spawnRes);
        }
        prefabs_->PopulateTrackScenery(world_.GetTrackDef(), world_.GetTrack(), *masterScene_);
        hud_.UpdateLoading(0.76f, "Initializing VFX, skidmarks & audio...");
        loadStage_ = LoadStage::AudioAndVfx;
        break;
    }
    case LoadStage::AudioAndVfx: {
        if (auto skRes{skidmarkPass_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetSampleCount())}; !skRes) {
            BGL_LOG_WARN("SkidmarkPass disabled: {}", skRes.error());
        }
        vfx_.Initialize();
        if (!appConfig_.headless) {
            (void)audio_.Initialize(soundEngine_, render::ResolveGamePath("assets/audio"));
        }
        hud_.UpdateLoading(0.92f, "Activating Coral Coast scene...");
        loadStage_ = LoadStage::ActivateWorld;
        break;
    }
    case LoadStage::ActivateWorld: {
        // Activate scene BEFORE SetQuadtreeBounds/SetClipPlanes per EngineCore contract
        ActivateScene(masterScene_, world_.GetTrackDef().id);
        SetQuadtreeBounds({{-1500.0f, -50.0f, -1500.0f}, {1500.0f, 300.0f, 1500.0f}});
        RebuildSpatialIndex();

        showBoundingBoxes_ = false;
        showSelectionBoundingBox_ = false;
        pipelineManager_.SetRayTracingEnabled(false);
        GetCamera().SetClipPlanes(0.25f, 2500.0f, 0.25f);
        ApplyTrackLightingPreset(world_.GetTrackDef().theme);

        chaseCam_.Reset(world_.GetCarState(), world_.GetTrack());
        SyncVisualCar(1.0f);
        const float floorY{render::EvaluateCoastalTerrainHeight(world_.GetCarState().worldPos.x,
                                                                world_.GetCarState().worldPos.z, world_.GetTrack())};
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
}

void RacerApp::ReloadTrackAssets() {
    auto trkDef{sim::ConfigLoader::LoadTrackDef(resolvedTrackPath_)};
    if (!trkDef) {
        BGL_LOG_WARN("Track hot-reload failed: {}", trkDef.error());
        return;
    }
    if (!world_.Initialize(world_.GetCarConfig(), *trkDef, 3)) {
        return;
    }
    (void)trackPass_.RebuildGeometry(world_.GetTrack(), world_.GetTrackDef().boostPads);
    (void)terrainPass_.RebuildGeometry(world_.GetTrack(), world_.GetTrackDef().theme.oceanLevelY);
    if (world_.GetTrackDef().theme.hasOcean) {
        (void)oceanPass_.RebuildGeometry(world_.GetTrack(), world_.GetTrackDef().theme.oceanLevelY);
    }
    (void)minimapPass_.RebuildGeometry(world_.GetTrack(), world_.GetTrackDef());

    masterScene_ = std::make_shared<bgl::scene::Scene>();
    prefabs_->ResetSceneRegistrations();
    if (auto spawnRes{prefabs_->SpawnPlayerCar("coupe", *masterScene_)}) {
        carRig_ = std::move(*spawnRes);
    }
    prefabs_->PopulateTrackScenery(world_.GetTrackDef(), world_.GetTrack(), *masterScene_);
    ActivateScene(masterScene_, world_.GetTrackDef().id);
    SetQuadtreeBounds({{-1500.0f, -50.0f, -1500.0f}, {1500.0f, 300.0f, 1500.0f}});
    RebuildSpatialIndex();
    GetCamera().SetClipPlanes(0.25f, 2500.0f, 0.25f);
    ApplyTrackLightingPreset(world_.GetTrackDef().theme);
    ResetRaceSession();
    BGL_LOG_INFO("Hot-reloaded track & coastal scenery.");
}

bool RacerApp::SaveCarConfigToDisk(const sim::CarConfig& cfg) {
    nlohmann::json j = {
        {"id", cfg.id},
        {"name", cfg.name},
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
            if (ev.window.event == SDL_WINDOWEVENT_RESIZED && ev.window.data1 > 0 && ev.window.data2 > 0) {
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
                if (ev.key.keysym.sym == SDLK_F3) {
                    showTelemetry_ = !showTelemetry_;
                } else if (ev.key.keysym.sym == SDLK_F4) {
                    showTuning_ = !showTuning_;
                } else if (ev.key.keysym.sym == SDLK_F5 && loadStage_ == LoadStage::Done) {
                    if (auto carCfg{sim::ConfigLoader::LoadCarConfig(resolvedCarPath_)}) {
                        hud_.SetCarConfig(*carCfg);
                        world_.UpdateCarConfig(*carCfg);
                    }
                    ReloadTrackAssets();
                }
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

void RacerApp::SyncVisualCar(float alpha) {
    if (!carRig_.wrapperRoot || !masterScene_) {
        return;
    }
    const auto& prev{world_.GetPrevCarState()};
    const auto& curr{world_.GetCarState()};
    const glm::vec3 visPos{glm::mix(prev.worldPos, curr.worldPos, alpha)};
    const glm::quat visRot{glm::slerp(prev.chassisRot, curr.chassisRot, alpha)};
    std::array<float, 4> visWheels{};
    for (size_t i{0}; i < 4; ++i) {
        visWheels[i] = glm::mix(prev.wheelSpinRad[i], curr.wheelSpinRad[i], alpha);
    }
    const float visSteer{glm::mix(prev.frontSteerVisualRad, curr.frontSteerVisualRad, alpha)};
    prefabs_->SyncCarPose(*masterScene_, carRig_, visPos, visRot, visWheels, visSteer);
}

int RacerApp::Run() {
    using Clock = std::chrono::steady_clock;
    auto prevTime{Clock::now()};

    constexpr double kFixedDt{1.0 / 120.0};
    constexpr double kMaxFrameDt{0.10};
    constexpr int kMaxSubsteps{8};

    while (IsRunning()) {
        const auto now{Clock::now()};
        const double rawDt{appConfig_.headless
                               ? (1.0 / 60.0)
                               : std::min(kMaxFrameDt, std::chrono::duration<double>(now - prevTime).count())};
        prevTime = now;
        const float dtFloat{static_cast<float>(std::max(rawDt, 0.0005))};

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
                BGL_LOG_INFO("Hot-reloaded coupe.json");
            }
        }
        if (reloadFlags.trackChanged) {
            ReloadTrackAssets();
        }

        world_.ClearEvents();
        if (!paused_) {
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
            SyncVisualCar(alpha);

            const auto& car{world_.GetCarState()};
            const auto& sess{world_.GetSessionState()};
            if (sess.phase == sim::RacePhase::Finished && !recordSubmittedForFinish_) {
                recordSubmittedForFinish_ = true;
                const double bestLap{std::min({sess.lapTimesSec[0], sess.lapTimesSec[1], sess.lapTimesSec[2]})};
                newRecordAchieved_ = saveManager_.SubmitResult(world_.GetTrackDef().id, sess.totalRaceTimeSec, bestLap,
                                                               car.totalDriftPts);
            }

            // Skidmarks from rear tire sockets
            const bool emitSkids{((car.driftState == sim::DriftState::ActiveDrift ||
                                   std::abs(car.slipAngleDeg) > 13.0f || car.isBraking) &&
                                  car.speedKmh > 40.0f)};
            const float skidAlpha{
                std::clamp(std::abs(car.slipAngleDeg) / 30.0f + (car.isBraking ? 0.5f : 0.0f), 0.25f, 0.92f)};
            const glm::vec3 carRight{std::cos(car.yawRad), 0.0f, std::sin(car.yawRad)};
            const glm::vec3 rlPos{carRig_.smokeRL ? glm::vec3{carRig_.smokeRL->worldTransform[3]}
                                                  : (car.worldPos - carRight * 0.83f)};
            const glm::vec3 rrPos{carRig_.smokeRR ? glm::vec3{carRig_.smokeRR->worldTransform[3]}
                                                  : (car.worldPos + carRight * 0.83f)};
            skidmarkPass_.EmitWheelTrail(0, {rlPos.x, car.trackGroundY + 0.025f, rlPos.z}, carRight, skidAlpha,
                                         emitSkids);
            skidmarkPass_.EmitWheelTrail(1, {rrPos.x, car.trackGroundY + 0.025f, rrPos.z}, carRight, skidAlpha,
                                         emitSkids);

            // Dynamic boost post-FX pulse
            auto& pp{pipelineManager_.GetPostProcessPass()};
            const float boostActive01{
                (car.boostActive || car.exitBoostTimer > 0.0f || car.boostPadTimer > 0.0f) ? 1.0f : 0.0f};
            pp.SetChromaticAberration(0.15f * boostActive01);
            pp.SetVignetteIntensity(0.06f + 0.22f * boostActive01);

            const float floorY{render::EvaluateCoastalTerrainHeight(car.worldPos.x, car.worldPos.z, world_.GetTrack())};
            chaseCam_.Update(GetCamera(), world_.GetCarConfig().camera, car, sess, world_.GetTrack(),
                             world_.GetLastEvents(), dtFloat, lookBackHeld, floorY);

            vfx_.UpdateAndSubmit(spriteRenderer_, car, carRig_, world_.GetLastEvents(), GetCamera().GetViewMatrix(),
                                 dtFloat);
        }

        audio_.Update(world_.GetCarState(), world_.GetSessionState(), world_.GetLastEvents(), lastThrottleInput_,
                      paused_, dtFloat);
        skybox_.AdvanceCloudTime(dtFloat);
        UpdateSimulation(dtFloat);

        const float instFps{1.0f / std::max(dtFloat, 0.0005f)};
        smoothedFps_ = glm::mix(smoothedFps_, instFps, 0.1f);
        const render::RacerHudTelemetry tele{
            .fps = smoothedFps_,
            .visiblePrimitives = static_cast<uint32_t>(pipelineManager_.GetVisiblePrimitiveCount()),
            .occludedPrimitives = static_cast<uint32_t>(pipelineManager_.GetOccludedPrimitiveCount()),
            .trackedHeapBytes = bgl::core::MemoryTracker::Instance().GetResidentRamBytes(),
        };
        const float aspect{static_cast<float>(gpuContext_.GetWidth()) /
                           std::max(1.0f, static_cast<float>(gpuContext_.GetHeight()))};
        GetCamera().Update(aspect);
        const glm::mat4 viewProj{GetCamera().GetViewProjectionMatrix()};
        const auto bestRec{saveManager_.GetRecord(world_.GetTrackDef().id)};
        hud_.Update(dtFloat, gpuContext_.GetWidth(), gpuContext_.GetHeight(), uiInput_, world_.GetCarState(),
                    world_.GetSessionState(), world_.GetLastEvents(), viewProj, tele, paused_, showTelemetry_,
                    showTuning_, newRecordAchieved_, &bestRec);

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
    terrainPass_.Render(hdrPass, frameView, sceneBg, lightVp, elapsedTime_);
    trackPass_.Render(hdrPass, frameView, sceneBg, lightVp, elapsedTime_, false);
}

void RacerApp::OnRenderTransparent(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView) {
    if (loadStage_ != LoadStage::Done) {
        return;
    }
    if (world_.GetTrackDef().theme.hasOcean) {
        oceanPass_.Render(transparentPass, frameView, sunDir_, sunElevation_, pipelineManager_.GetHorizonFog(),
                          elapsedTime_);
    }
    skidmarkPass_.Render(transparentPass, frameView);
}

void RacerApp::OnPrepareOverlay() {
    hud_.SetBackdropTextureView(pipelineManager_.GetUiBackdropView());
}

void RacerApp::OnRenderOverlay(bgl::rhi::RenderPassEncoder& swapchainPass) {
    if (loadStage_ == LoadStage::Done) {
        minimapPass_.Render(swapchainPass, gpuContext_.GetWidth(), gpuContext_.GetHeight(), world_.GetCarState());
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
    skidmarkPass_.Shutdown();
    oceanPass_.Shutdown();
    terrainPass_.Shutdown();
    trackPass_.Shutdown();
    if (prefabs_) {
        prefabs_->Clear();
        prefabs_.reset();
    }
    masterScene_.reset();
    EngineCore::Shutdown();
}

} // namespace racer::app
