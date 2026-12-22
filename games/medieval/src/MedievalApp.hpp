/**
 * @file MedievalApp.hpp
 * @brief Native SDL2 application shell for the medieval settlement game ("Dorf & Stein") built on EngineCore.
 */
#ifndef MEDIEVAL_GAME_MEDIEVALAPP_HPP
#define MEDIEVAL_GAME_MEDIEVALAPP_HPP

#include "core/Gamepad.hpp"
#include "engine/EngineCore.hpp"
#include "render/AudioAdapter.hpp"
#include "render/FloraSystem.hpp"
#include "render/GameHud.hpp"
#include "render/Overlay3D.hpp"
#include "render/PrefabRegistry.hpp"
#include "render/TerrainPass.hpp"
#include "render/VillagerAnim.hpp"
#include "render/WaterPass.hpp"
#include "sim/GameTypes.hpp"
#include "sim/SettlementWorld.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace medieval {

/**
 * @brief Startup configuration for @ref MedievalApp.
 */
struct MedievalAppConfig {
    uint32_t width{1280};                                           ///< Initial viewport width in pixels.
    uint32_t height{720};                                           ///< Initial viewport height in pixels.
    bgl::core::BackendType backend{bgl::core::BackendType::WebGpu}; ///< Graphics backend (Vulkan or WebGPU).
    bool headless{false};                                           ///< Run without creating a visible OS window.
    bool enableValidation{false};                                   ///< Enable backend GPU validation layers.
    bool instantBuild{false};                                       ///< Complete newly placed buildings immediately.
    uint64_t maxFrames{0};                                          ///< Auto-exit after N frames when > 0.
    std::string screenshotPath{};                                   ///< Optional PNG capture destination on exit.
};

/**
 * @class MedievalApp
 * @brief Hosts the simulation (@ref sim::SettlementWorld), rendering passes, HUD, and input loop.
 */
class MedievalApp final : public bgl::engine::EngineCore {
public:
    MedievalApp();
    ~MedievalApp() override;

    /**
     * @brief Initializes windowing, RHI context, prefabs, world state, terrain/water passes, audio, and HUD.
     */
    bgl::core::Result<void> Initialize(const MedievalAppConfig& config);

    /**
     * @brief Runs the main frame loop until window close or @ref MedievalAppConfig::maxFrames is reached.
     * @return Process exit code (`0` on clean exit).
     */
    int Run();

    /**
     * @brief Releases game-side GPU passes, audio, HUD, and engine resources.
     */
    void Shutdown() override;

protected:
    /** @brief Draws the frustum-culled terrain chunks into the opaque HDR pass. */
    void OnRenderOpaque(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView) override;
    /** @brief Draws water, selection rings, and road previews into the transparent HDR pass. */
    void OnRenderTransparent(bgl::rhi::RenderPassEncoder& transparentPass,
                             const bgl::gpu::FrameView& frameView) override;
    /** @brief Updates and lays out the retained SDF HUD before swapchain submission. */
    void OnPrepareOverlay() override;
    /** @brief Renders the retained SDF HUD onto the swapchain pass. */
    void OnRenderOverlay(bgl::rhi::RenderPassEncoder& swapchainPass) override;

private:
    void PollInput(sim::RtsInputState& outInput);
    void UpdateRtsCamera(float dt, const sim::RtsInputState& in);
    void SetupInitialWorld();
    void RebuildSceneFromWorld();
    void PreloadAllPrefabs();
    void SyncSceneVisuals(float dt);
    void HandleToolInteraction(const sim::RtsInputState& in);
    void SaveWorldToDisk();
    void LoadWorldFromDisk();
    void SaveScreenshotPng(std::string_view outPath);

    void SpawnBuildingVisual(const sim::BuildingEntity& b);
    void SpawnDecoVisual(const sim::DecoPropEntity& p);

    MedievalAppConfig appConfig_{};
    sim::SettlementWorld world_{};
    std::unique_ptr<render::PrefabRegistry> prefabs_{};
    render::TerrainPass terrainPass_{};
    render::WaterPass waterPass_{};
    render::Overlay3D overlay3D_{};
    render::VillagerAnim actorAnims_{};
    render::FloraSystem flora_{};
    render::AudioAdapter audioAdapter_{};
    render::GameHud hud_{};
    bgl::ui::UiInputState uiInput_{};
    bool hudReady_{false};

    std::unordered_map<uint32_t, std::shared_ptr<bgl::scene::SceneNode>> buildingNodes_{};
    std::unordered_map<uint32_t, std::string> buildingVisualModel_{};
    std::unordered_map<uint32_t, bool> syncedVillagers_{};
    std::unordered_map<uint32_t, bool> syncedAnimals_{};
    std::vector<std::shared_ptr<bgl::scene::SceneNode>> decoNodes_{};

    std::shared_ptr<bgl::scene::SceneNode> ghostNode_{};
    std::string ghostTypeId_{};
    bool ghostVisible_{false};
    bool ghostValid_{false};
    std::string ghostReason_{};
    glm::ivec2 hoverGrid_{128, 128};
    std::optional<glm::ivec2> roadDragStart_{};
    std::optional<glm::ivec2> lastRoadPreviewStart_{};
    std::optional<glm::ivec2> lastRoadPreviewEnd_{};
    std::vector<glm::ivec2> roadPreviewPath_{};
    float desireFlushAccum_{0.0f};

    // RTS camera state (smoothed with unscaled dt)
    glm::vec2 targetXZ_{0.0f, 0.0f};
    float targetYaw_{glm::radians(38.0f)};
    float smoothYaw_{glm::radians(38.0f)};
    float targetDistance_{26.0f};
    float smoothDistance_{26.0f};
    float pitchOffsetDeg_{0.0f};

    bool lmbDownPrev_{false};
    bool lmbDragged_{false};
    glm::vec2 lmbDownPosPx_{0.0f, 0.0f};
    float rainWetness_{0.0f};
    float fpsSmooth_{60.0f};
    uint64_t frameCount_{0};
    bgl::core::Gamepad gamepad_{};
    bgl::core::GamepadState prevPadState_{};
};

} // namespace medieval

#endif // MEDIEVAL_GAME_MEDIEVALAPP_HPP
