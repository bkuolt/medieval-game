/**
 * @file GameHud.hpp
 * @brief Retained-mode Parchment & Oak SDF HUD with icon atlas and throttled updates.
 */
#ifndef MEDIEVAL_RENDER_GAMEHUD_HPP
#define MEDIEVAL_RENDER_GAMEHUD_HPP

#include "rhi/Device.hpp"
#include "sim/GameTypes.hpp"
#include "ui/UiContext.hpp"
#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace medieval::render {

struct HudCallbacks {
    std::function<void()> onStartGame;
    std::function<void(uint8_t)> onSetSpeed;
    std::function<void()> onToggleWeather;
    std::function<void(float)> onSetTimeOfDay;
    std::function<void()> onSave;
    std::function<void()> onLoad;
    std::function<void()> onToggleInstantBuild;
    std::function<void(sim::BuildToolKind, std::string_view)> onSelectTool;
    std::function<void(uint32_t)> onTogglePause;
    std::function<void(uint32_t, int)> onAdjustWorkers;
    std::function<void(uint32_t)> onUpgradeBuilding;
    std::function<void(uint32_t)> onDemolishBuilding;
    std::function<void()> onToggleFollowVillager;
    std::function<void(uint32_t)> onFocusBuilding;
    std::function<void()> onTriggerFeast;
};

class GameHud {
public:
    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                       HudCallbacks callbacks);
    void Update(float dt, uint32_t width, uint32_t height, const bgl::ui::UiInputState& input);
    void Sync(const sim::UiSnapshot& snap, const glm::mat4& viewProj, uint32_t width, uint32_t height);
    void SetBackdropTextureView(bgl::rhi::TextureViewHandle view);
    void Render(bgl::rhi::RenderPassEncoder& pass, uint32_t width, uint32_t height);
    void Shutdown();

    [[nodiscard]] bool WantsMouse() const noexcept;
    [[nodiscard]] bool WantsKeyboard() const noexcept;
    void ToggleDebug() noexcept { showDebug_ = !showDebug_; }
    void TogglePhotoMode() noexcept { photoMode_ = !photoMode_; }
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
