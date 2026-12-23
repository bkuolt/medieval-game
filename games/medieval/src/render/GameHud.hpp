/**
 * @file GameHud.hpp
 * @brief Retained-mode Parchment & Oak SDF HUD with icon atlas and throttled updates.
 */
#ifndef MEDIEVAL_RENDER_GAMEHUD_HPP
#define MEDIEVAL_RENDER_GAMEHUD_HPP

#include "core/FrameStats.hpp"
#include "rhi/Device.hpp"
#include "sim/GameTypes.hpp"
#include "ui/UiContext.hpp"
#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace medieval::render {

/**
 * @brief Action callbacks wired by @ref MedievalApp to respond to HUD interactions.
 */
struct HudCallbacks {
    std::function<void()> onStartGame;                                      ///< Dismiss title screen and start play.
    std::function<void(uint8_t)> onSetSpeed;                                ///< Set simulation speed multiplier.
    std::function<void()> onToggleWeather;                                  ///< Cycle weather preset.
    std::function<void(float)> onSetTimeOfDay;                              ///< Scrub time-of-day clock (`[0, 24)`).
    std::function<void()> onSave;                                           ///< Save settlement state to disk.
    std::function<void()> onLoad;                                           ///< Load settlement state from disk.
    std::function<void()> onToggleInstantBuild;                             ///< Toggle instant building completion.
    std::function<void(sim::BuildToolKind, std::string_view)> onSelectTool; ///< Select build/road/demolish tool.
    std::function<void(uint32_t)> onTogglePause;                            ///< Pause or resume a building.
    std::function<void(uint32_t, int)> onAdjustWorkers;                     ///< Increment/decrement assigned workers.
    std::function<void(uint32_t)> onUpgradeBuilding;                        ///< Upgrade selected building.
    std::function<void(uint32_t)> onDemolishBuilding;                       ///< Demolish selected building.
    std::function<void()> onToggleFollowVillager;                           ///< Toggle shoulder-cam tracking.
    std::function<void(uint32_t)> onFocusBuilding;                          ///< Pan camera to building ID.
    std::function<void()> onTriggerFeast;                                   ///< Trigger the village feast morale event.
};

/**
 * @class GameHud
 * @brief Retained-mode analytical SDF HUD ("Parchment & Oak") with a 1024×1024 icon atlas,
 *        build dock, recipe inspector, warning badges, live FPS readout, and `[F3]` telemetry.
 */
class GameHud {
public:
    /** @brief Creates the UI context, loads font & icon atlas, and constructs retained widgets. */
    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                       HudCallbacks callbacks);
    /** @brief Advances UI animations, processes pointer/keyboard input, and computes layout. */
    void Update(float dt, uint32_t width, uint32_t height, const bgl::ui::UiInputState& input);
    /** @brief Synchronizes retained widget values and projected warning badges against `snap`. */
    void Sync(const sim::UiSnapshot& snap, const glm::mat4& viewProj, uint32_t width, uint32_t height);
    /** @brief Assigns the scene backdrop texture used for frosted-glass UI panels. */
    void SetBackdropTextureView(bgl::rhi::TextureViewHandle view);
    /** @brief Emits all HUD draw commands into the swapchain render pass. */
    void Render(bgl::rhi::RenderPassEncoder& pass, uint32_t width, uint32_t height);
    /** @brief Tears down GPU resources owned by the UI context. */
    void Shutdown();

    /** @brief Returns `true` when the pointer is hovering or captured by a HUD widget. */
    [[nodiscard]] bool WantsMouse() const noexcept;
    /** @brief Returns `true` when a HUD widget holds keyboard focus. */
    [[nodiscard]] bool WantsKeyboard() const noexcept;
    /** @brief Toggles the `[F3]` performance & LOD telemetry overlay. */
    void ToggleDebug() noexcept { showDebug_ = !showDebug_; }
    /** @brief Toggles clean photo mode (hides non-essential HUD panels). */
    void TogglePhotoMode() noexcept { photoMode_ = !photoMode_; }
    /** @brief Returns `true` when photo mode is active. */
    [[nodiscard]] bool IsPhotoMode() const noexcept { return photoMode_; }

private:
    bgl::ui::UiContext ui_{};
    HudCallbacks cb_{};
    bool initialized_{false};
    bool showDebug_{false};
    bool photoMode_{false};
    size_t activeTab_{0};
    uint32_t selectedEntityId_{0};
    uint64_t lastUiStateVersion_{UINT64_MAX};
    float fpsEma_{60.0f};
    float frameMsEma_{16.6f};
    bgl::core::FrameStats frameStats_{60u, 0.0f};
    float fpsTextAccum_{0.25f};
    std::vector<float> frameMsHistory_{};

    // Retained handles
    bgl::ui::UiWidget titlePanel_{};
    bgl::ui::UiWidget topPanel_{};
    std::array<bgl::ui::UiWidget, sim::kItemCount> resItemLabels_{};
    bgl::ui::UiWidget popLabel_{};
    bgl::ui::UiWidget moralLabel_{};
    bgl::ui::UiWidget feastBtn_{};
    bgl::ui::UiWidget questLabel_{};

    bgl::ui::UiWidget fpsPanel_{};
    bgl::ui::UiWidget fpsBtn_{};

    bgl::ui::UiWidget ctrlPanel_{};
    bgl::ui::UiWidget weatherBtn_{};
    bgl::ui::UiWidget instantBtn_{};
    bgl::ui::UiWidget timeSlider_{};
    bgl::ui::UiWidget debugPanel_{};
    bgl::ui::UiWidget debugStats_{};
    bgl::ui::UiWidget debugLodStats_{};
    bgl::ui::UiWidget debugSpark_{};

    bgl::ui::UiWidget dockPanel_{};
    bgl::ui::UiWidget modeBadge_{};
    std::array<bgl::ui::UiWidget, 4> tabContainers_{};

    bgl::ui::UiWidget inspectorPanel_{};
    bgl::ui::UiWidget inspTitle_{};
    bgl::ui::UiWidget inspStatus_{};
    bgl::ui::UiWidget inspProgress_{};
    bgl::ui::UiWidget inspStorage_{};
    bgl::ui::UiWidget inspWorkers_{};
    bgl::ui::UiWidget pauseBtn_{};
    bgl::ui::UiWidget upgradeBtn_{};
    bgl::ui::UiWidget demolishBtn_{};
    bgl::ui::UiWidget workerPlusBtn_{};
    bgl::ui::UiWidget workerMinusBtn_{};
    bgl::ui::UiWidget followBtn_{};

    std::array<bgl::ui::UiWidget, 6> warningBadges_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_GAMEHUD_HPP
