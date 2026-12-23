/**
 * @file RacerApp.hpp
 * @brief Native SDL2 runtime shell for the 3D Arcade Racer (Multi-Biome, 5 AI Rivals, Ghost, Rain, Night Neon, --rt).
 */
#ifndef RACER_APP_RACERAPP_HPP
#define RACER_APP_RACERAPP_HPP

#include "app/ChaseCamController.hpp"
#include "app/ConfigHotReload.hpp"
#include "app/HapticMixer.hpp"
#include "app/InputRouter.hpp"
#include "app/SaveManager.hpp"
#include "core/Sprite.hpp"
#include "core/Types.hpp"
#include "engine/EngineCore.hpp"
#include "gpu/GpuParticleSystem.hpp"
#include "render/BeachTerrainPass.hpp"
#include "render/MinimapPass.hpp"
#include "render/OceanPass.hpp"
#include "render/RacerAudio.hpp"
#include "render/RacerHud.hpp"
#include "render/RacerPrefabManager.hpp"
#include "render/RacerVfx.hpp"
#include "render/SkidmarkPass.hpp"
#include "render/TrackPass.hpp"
#include "sim/RaceWorld.hpp"
#include "ui/UiTypes.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace racer::app {

enum class TimeOfDayMode : uint8_t {
    Day = 0,
    GoldenSunset,
    NightNeon,
};

enum class QualityPreset : uint8_t {
    LowWasm = 0,
    BalancedWebGpu = 1,
    RealisticHigh = 2,
    Ultra = 3,
};

struct RacerAppConfig {
    uint32_t width{1280};
    uint32_t height{720};
    uint32_t msaaSamples{0}; ///< 0 = determined by qualityPreset
    QualityPreset qualityPreset{QualityPreset::BalancedWebGpu};
    bgl::core::BackendType backend{bgl::core::BackendType::WebGpu};
    bool fullscreen{true};
    bool vsync{true};
    bool headless{false};
    bool enableValidation{false};
    bool pauseOnFocusLost{true};
    bool enableRayTracing{false};
    bool reverseTrack{false};
    bool initialRain{false};
    TimeOfDayMode initialTimeMode{TimeOfDayMode::Day};
    uint64_t maxFrames{0};
    std::string screenshotPath{};
    std::string trackPath{"data/tracks/coral_coast.json"};
    std::string carPath{"data/cars/coupe.json"};
};

class RacerApp final : public bgl::engine::EngineCore {
public:
    RacerApp();
    ~RacerApp() override;

    bgl::core::Result<void> Initialize(const RacerAppConfig& config);
    int Run();
    void Shutdown() override;

protected:
    void OnBeforeGpuSimulate(bgl::rhi::CommandEncoder& encoder, float dt) override;
    void OnRenderShadow(bgl::rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj) override;
    void OnRenderOpaque(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView) override;
    void OnRenderTransparent(bgl::rhi::RenderPassEncoder& transparentPass,
                             const bgl::gpu::FrameView& frameView) override;
    void OnPrepareOverlay() override;
    void OnRenderOverlay(bgl::rhi::RenderPassEncoder& swapchainPass) override;

private:
    enum class LoadStage : uint8_t {
        TrackMesh = 0,
        TerrainAndOcean,
        SceneryProps,
        AudioAndVfx,
        ActivateWorld,
        Done,
    };

    bgl::core::Result<void> StepLoadingStage();
    void PumpEventsAndInput(float rawDt);
    void ApplyTrackLightingPreset(const sim::TrackThemeDef& theme);
    void SpawnAllVehicles();
    void SyncVisualCars(float alpha, float animTimeSec);
    void AnimateScenery(float animTimeSec);
    void UpdatePhotoCamera(float rawDt);
    void CycleGameMode();
    void ResetRaceSession();
    void ReloadTrackAssets();
    void SwitchTrack(const std::string& newTrackRelPath);
    void SwitchCar(const std::string& newCarRelPath);
    bool SaveCarConfigToDisk(const sim::CarConfig& cfg);
    void SaveScreenshotPng(std::string_view outPath);

    RacerAppConfig appConfig_{};
    sim::RaceWorld world_{};
    InputRouter inputRouter_{};
    HapticMixer hapticMixer_{};
    ChaseCamController chaseCam_{};
    SaveManager saveManager_{};
    ConfigHotReload hotReload_{};

    std::shared_ptr<bgl::scene::Scene> masterScene_{};
    std::unique_ptr<render::RacerPrefabManager> prefabs_{};
    render::CarVisualRig carRig_{};
    std::array<render::CarVisualRig, sim::AiRivalController::kNumRivals> rivalRigs_{};
    render::CarVisualRig ghostRig_{};
    render::SceneryAnimHandles sceneryAnims_{};
    struct DynamicSpotSlot {
        std::shared_ptr<bgl::scene::SceneNode> node{};
        int lightIndex{-1};
    };
    std::array<DynamicSpotSlot, 3> rivalSpotPool_{};

    render::TrackPass trackPass_{};
    render::BeachTerrainPass terrainPass_{};
    render::OceanPass oceanPass_{};
    render::SkidmarkPass skidmarkPass_{};
    bgl::gpu::GpuParticleSystem gpuSmokeParticles_{};
    bgl::gpu::GpuParticleSystem weatherParticles_{};
    render::RacerVfx vfx_{};
    render::MinimapPass minimapPass_{};
    render::RacerHud hud_{};
    render::RacerAudio audio_{};

    bgl::ui::UiInputState uiInput_{};
    LoadStage loadStage_{LoadStage::TrackMesh};

    TimeOfDayMode timeMode_{TimeOfDayMode::Day};
    bool isRain_{false};
    bool photoDofMode_{false};
    bool photoMode_{false};
    float photoYaw_{0.65f};
    float photoPitch_{0.18f};
    float photoDist_{6.2f};
    float photoDofFocusDist_{6.2f};
    bool photoDragging_{false};
    float lightningTimer_{6.5f};
    float lightningFlash_{0.0f};
    float thunderDelayTimer_{-1.0f};
    float baseBloomIntensity_{0.28f};
    bool paused_{false};
    bool useMph_{false};
    uint8_t colorblindMode_{0};
    uint8_t playerLiveryIdx_{0};
    bool showTelemetry_{false};
    bool showTuning_{false};
    // Beta-06: 20 s Instant-Replay ring buffer (400 frames @ 20 Hz)
    struct ReplayFrame {
        sim::ArcadeCarState player{};
        std::array<sim::ArcadeCarState, sim::AiRivalController::kNumRivals> rivals{};
        glm::vec3 camPos{0.0f};
        glm::vec3 camTarget{0.0f};
    };
    std::vector<ReplayFrame> replayBuf_{};
    size_t replayWriteIdx_{0};
    bool replayActive_{false};
    float replayRecordAccum_{0.0f};
    float replayCursor_{0.0f};
    std::shared_ptr<bgl::core::SpriteTexture> lampHaloTex_{};
    bool recordSubmittedForFinish_{false};
    bool newRecordAchieved_{false};
    float lastThrottleInput_{0.0f};
    double simAccumulator_{0.0};
    float smoothedFrameDt_{1.0f / 60.0f};
    float smoothedFps_{60.0f};
    uint64_t frameCount_{0};
    std::string resolvedCarPath_{};
    std::string resolvedTrackPath_{};
};

} // namespace racer::app

#endif // RACER_APP_RACERAPP_HPP
