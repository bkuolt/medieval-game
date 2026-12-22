/**
 * @file RacerHud.hpp
 * @brief Arcade racing HUD (bgl::ui) with floating outlined typography, world-space drift counter,
 *        -12 deg skewed boost bar, action popups, finish summary, F3 telemetry, F4 live tuning, and pause menu.
 */
#ifndef RACER_RENDER_RACERHUD_HPP
#define RACER_RENDER_RACERHUD_HPP

#include "app/SaveManager.hpp"
#include "core/Types.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "sim/RacerTypes.hpp"
#include "ui/UiContext.hpp"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <span>
#include <string>

namespace racer::render {

struct RacerHudCallbacks {
    std::function<void()> onResume{};
    std::function<void()> onRestart{};
    std::function<void(const sim::CarConfig&)> onTuningChanged{};
    std::function<bool(const sim::CarConfig&)> onSaveCarConfig{};
    std::function<void(const std::string&)> onSelectTrack{};
    std::function<void(const std::string&)> onSelectCar{};
    std::function<void()> onCycleTimeOfDay{};
    std::function<void()> onToggleWeather{};
    std::function<void()> onToggleGhost{};
};

struct RacerHudTelemetry {
    float fps{60.0f};
    uint32_t visiblePrimitives{0};
    uint32_t occludedPrimitives{0};
    size_t trackedHeapBytes{0};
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

    void Update(float dt, uint32_t vpW, uint32_t vpH, bgl::ui::UiInputState& uiInput, const sim::ArcadeCarState& car,
                const sim::RaceSessionState& session, std::span<const sim::SimEvent> events, const glm::mat4& viewProj,
                const RacerHudTelemetry& telemetry, bool paused, bool showTelemetry, bool showTuning,
                bool newRecordAchieved, const app::TrackRecord* trackRecord);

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
    bool ready_{false};
    RacerHudCallbacks cb_{};
    sim::CarConfig liveTuningCfg_{};

    // Floating arcade HUD widgets
    bgl::ui::UiWidget topLeftPanel_{};
    bgl::ui::UiWidget posValLbl_{};
    bgl::ui::UiWidget lapTagLbl_{};
    bgl::ui::UiWidget lapValLbl_{};
    bgl::ui::UiWidget timeTagLbl_{};
    bgl::ui::UiWidget timeValLbl_{};

    bgl::ui::UiWidget bottomRightPanel_{};
    bgl::ui::UiWidget speedValLbl_{};
    bgl::ui::UiWidget gearLbl_{};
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
};

} // namespace racer::render

#endif // RACER_RENDER_RACERHUD_HPP
