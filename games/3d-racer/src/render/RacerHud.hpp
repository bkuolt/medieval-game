/**
 * @file RacerHud.hpp
 * @brief Arcade racing HUD (bgl::ui) with floating outlined typography, RPM/slip/boost bars,
 *        rival gap tower, world-space drift counter, action popups, finish medals, F3 telemetry,
 *        F4 live tuning, photo mode, and pause menu.
 */
#ifndef RACER_RENDER_RACERHUD_HPP
#define RACER_RENDER_RACERHUD_HPP

#include "app/SaveManager.hpp"
#include "core/Types.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "sim/RaceWorld.hpp"
#include "sim/RacerTypes.hpp"
#include "ui/UiContext.hpp"
#include "ui/UiLoadingOverlay.hpp"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace racer::render {

struct RacerGapEntry {
    std::string_view name{};
    float gapSec{0.0f};
    bool ahead{true};
    glm::vec3 color{1.0f};
};

struct RacerHudExtra {
    std::span<const RacerGapEntry> gaps{};
    std::span<const sim::RacerStandingEntry> standings{};
    std::optional<float> liveDeltaSec{};
    sim::GameMode gameMode{sim::GameMode::ArcadeRace};
    const sim::TrackMedalsDef* medals{nullptr};
    int32_t grandPrixPts{0};
    int32_t grandPrixRound{0};
    bool photoMode{false};
    bool replayActive{false};
    bool useMph{false};
    uint8_t colorblindMode{0}; ///< 0=Normal, 1=Deuteranopia, 2=Protanopia, 3=Tritanopia
    float eliminatorTimerSec{20.0f};
    int32_t eliminatorActiveCount{6};
    bool playerEliminated{false};
    std::string_view photoGradeName{};
};

struct RacerHudCallbacks {
    std::function<void()> onResume{};
    std::function<void()> onRestart{};
    std::function<void()> onQuit{};
    std::function<void(const sim::CarConfig&)> onTuningChanged{};
    std::function<bool(const sim::CarConfig&)> onSaveCarConfig{};
    std::function<void(const std::string&)> onSelectTrack{};
    std::function<void(const std::string&)> onSelectCar{};
    std::function<void()> onCycleTimeOfDay{};
    std::function<void()> onToggleWeather{};
    std::function<void()> onToggleGhost{};
    std::function<void()> onCycleGameMode{};
    std::function<void()> onCycleAiDifficulty{};
    std::function<void()> onCycleLivery{};
    std::function<void()> onToggleUnits{};
    std::function<void()> onCycleColorblind{};
    std::function<void()> onToggleReplay{};
};

struct RacerHudTelemetry {
    float fps{60.0f};
    uint32_t visiblePrimitives{0};
    uint32_t occludedPrimitives{0};
    size_t trackedHeapBytes{0};
    std::string gpuTimingsSummary{};
};

class RacerHud {
public:
    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                       const sim::CarConfig& initialCarCfg, RacerHudCallbacks callbacks);

    void SetBackdropTextureView(bgl::rhi::TextureViewHandle view) {
        if (ready_) {
            ui_.SetBackdropTextureView(view);
        }
    }

    void ShowLoading(const std::string& title, const std::string& status, float progress01);
    void UpdateLoading(float progress01, const std::string& status);
    void HideLoading(bool immediate = false);
    void SetCarConfig(const sim::CarConfig& cfg) noexcept { liveTuningCfg_ = cfg; }
    void SetTrackName(std::string_view name) { trackName_ = std::string{name}; }
    void ShowModeToast(std::string_view text) {
        if (!ready_) {
            return;
        }
        actionPopupLbl_.SetText(std::string{text});
        actionPopupLbl_.SetColor({0.25f, 0.94f, 1.0f, 1.0f});
        actionPopupTimer_ = 1.2f;
    }

    void Update(float dt, uint32_t vpW, uint32_t vpH, bgl::ui::UiInputState& uiInput, const sim::ArcadeCarState& car,
                const sim::RaceSessionState& session, std::span<const sim::SimEvent> events, const glm::mat4& viewProj,
                const RacerHudTelemetry& telemetry, bool paused, bool showTelemetry, bool showTuning,
                bool newRecordAchieved, const app::TrackRecord* trackRecord, const RacerHudExtra& extra = {});

    void Render(bgl::rhi::RenderPassEncoder& swapchainPass, uint32_t vpW, uint32_t vpH) {
        if (ready_) {
            ui_.Render(swapchainPass, vpW, vpH);
        }
    }

    [[nodiscard]] bool IsReady() const noexcept { return ready_; }
    [[nodiscard]] bool WantsKeyboard() const noexcept { return ready_ && ui_.WantsKeyboard(); }

    void Shutdown() noexcept;

private:
    bgl::ui::UiContext ui_{};
    bgl::ui::UiLoadingOverlay loadingOverlay_{};
    bool ready_{false};
    RacerHudCallbacks cb_{};
    sim::CarConfig liveTuningCfg_{};
    std::string trackName_{"Track"};

    // Floating arcade HUD widgets
    bgl::ui::UiWidget topLeftPanel_{};
    bgl::ui::UiWidget posValLbl_{};
    bgl::ui::UiWidget lapTagLbl_{};
    bgl::ui::UiWidget lapValLbl_{};
    bgl::ui::UiWidget timeTagLbl_{};
    bgl::ui::UiWidget timeValLbl_{};
    bgl::ui::UiWidget gapTowerLbl_{};

    bgl::ui::UiWidget bottomRightPanel_{};
    bgl::ui::UiWidget speedValLbl_{};
    bgl::ui::UiWidget gearLbl_{};
    bgl::ui::UiWidget rpmBar_{};
    bgl::ui::UiWidget slipBar_{};
    bgl::ui::UiWidget boostBar_{};

    bgl::ui::UiWidget driftWorldPanel_{};
    bgl::ui::UiWidget driftWorldLbl_{};

    bgl::ui::UiWidget actionPopupPanel_{};
    bgl::ui::UiWidget actionPopupLbl_{};
    float actionPopupTimer_{0.0f};

    bgl::ui::UiWidget centerBannerPanel_{};
    bgl::ui::UiWidget centerBannerLbl_{};

    bgl::ui::UiWidget finishPanel_{};
    bgl::ui::UiWidget finishBodyLbl_{};

    bgl::ui::UiWidget telemetryPanel_{};
    bgl::ui::UiWidget telemetryLbl_{};
    bgl::ui::UiWidget tuningPanel_{};
    bgl::ui::UiWidget pausePanel_{};
    bgl::ui::UiWidget gameModeBtn_{};
};

} // namespace racer::render

#endif // RACER_RENDER_RACERHUD_HPP
