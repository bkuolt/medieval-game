/**
 * @file EngineCore.hpp
 * @brief Reusable engine runtime: native window, RHI graphics context, scene loading, picking, sun/time-of-day
 *        and the full HDR frame render sequence. Contains no viewer UI or hotkeys.
 */
#ifndef BGL_ENGINE_ENGINECORE_HPP
#define BGL_ENGINE_ENGINECORE_HPP

#include "audio/SoundEngine.hpp"
#include "core/Camera.hpp"
#include "core/EventBus.hpp"
#include "core/Gamepad.hpp"
#include "core/Types.hpp"
#include "engine/EngineModule.hpp"
#include "gpu/Context.hpp"
#include "gpu/GpuFrameProfiler.hpp"
#include "gpu/GpuParticleSystem.hpp"
#include "gpu/Pipeline.hpp"
#include "gpu/RenderFeature.hpp"
#include "gpu/Skybox.hpp"
#include "gpu/SpriteRenderer.hpp"
#include "scene/AssetManager.hpp"
#include "scene/FastGltfLoader.hpp"
#include "scene/Quadtree.hpp"
#include "scene/RayPicker.hpp"
#include "scene/Scene.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

struct SDL_Window;
#if defined(BGL_PLATFORM_NATIVE)
union SDL_Event;
#endif

namespace bgl::ui {
struct UiInputState;
} // namespace bgl::ui

namespace bgl::engine {

/**
 * @struct EngineRunConfig
 * @brief Options driving the reusable @ref EngineCore::Run frame loop.
 */
struct EngineRunConfig {
    uint64_t maxFrames{0};
    std::string screenshotPath{};
    bool autoStepSimulation{true};
    float fixedTimestepHz{0.0f};
    float maxFrameDtSec{0.10f};
    bool lockHeadlessDtTo60Hz{false};
    ui::UiInputState* uiInput{nullptr};
};

/**
 * @struct EngineCoreConfig
 * @brief Minimal startup parameters of the engine runtime.
 */
struct EngineCoreConfig {
    uint32_t width{1280};
    uint32_t height{720};
    uint32_t sampleCount{4};
    std::string windowTitle{}; ///< Empty = bgl::kEngineName
    core::BackendType backend{core::BackendType::Auto};
    bool fullscreen{false};
    bool vsync{true};
    bool headless{false};
    bool enableValidation{false};
};

/**
 * @class EngineCore
 * @brief Window + GPU + scene + render-sequence runtime shared by the viewer and the public bgl::Engine.
 */
class EngineCore {
public:
    EngineCore();
    virtual ~EngineCore();
    EngineCore(const EngineCore&) = delete;
    EngineCore& operator=(const EngineCore&) = delete;

    /** @brief Creates window (native), RHI context, pipelines, skybox, audio, glTF loader. Does NOT load a scene. */
    core::Result<void> Initialize(const EngineCoreConfig& config);

    /** @brief Advances engine simulation: shader hot-reload, animation, quadtree refit, weather, auto-LOD, day/night,
     * camera matrices, audio listener. */
    void UpdateSimulation(float deltaTime);

    /** @brief Synchronizes camera projection matrices and spatial audio listener with the current viewport. */
    void SyncCameraAndListener() noexcept;

    /** @brief Records and submits all rendering passes (shadow map, HDR clustered PBR, post-process, tonemap, overlay
     * hook). */
    void Render();

    /** @brief Releases GPU resources and the native window. Safe to call twice. */
    virtual void Shutdown();

    /**
     * @brief Pumps SDL window/input/drop/gamepad events once per frame into `bgl::Input` and optional `UiInputState`.
     * @return `false` if quit was requested.
     */
    bool PumpPlatformEvents(float dt, ui::UiInputState* optionalUiInput = nullptr);

    /**
     * @brief Executes the standard frame loop (events, optional fixed-timestep hook, update, render, screenshot).
     */
    int Run(const EngineRunConfig& runCfg = {});

    /**
     * @brief Captures the current headless presentation surface and writes it as a PNG file.
     */
    [[nodiscard]] core::Result<void> SaveScreenshot(std::string_view outputPath);

    /** @brief Loads and decodes a PNG/JPEG/WebP/KTX2 sprite texture from a path, VFS URI, or URL. */
    [[nodiscard]] core::Result<std::shared_ptr<core::SpriteTexture>> LoadSpriteTexture(std::string_view pathOrUrl,
                                                                                       bool nearestFilter = false);

    /** @brief Decodes raw PNG/JPEG/WebP/KTX2 image bytes into a `core::SpriteTexture`. */
    [[nodiscard]] core::Result<std::shared_ptr<core::SpriteTexture>>
    LoadSpriteTexture(std::span<const uint8_t> data, std::string_view formatHint = {}, bool nearestFilter = false);

    /** @brief Toggles rendering of 3D scene and mesh primitive bounding boxes. */
    void ToggleBoundingBoxes() noexcept { showBoundingBoxes_ = !showBoundingBoxes_; }

    /** @brief Toggles rendering of spatial Quadtree ground partition cells. */
    void ToggleQuadtreeBounds() noexcept { showQuadtreeBounds_ = !showQuadtreeBounds_; }

    /** @brief Selects active glTF animation by index (-1 to disable). */
    void SetAnimation(int index) noexcept {
        if (activeScene_)
            activeScene_->SetAnimation(index);
    }

    /** @brief Returns currently playing animation index or -1. */
    [[nodiscard]] int GetActiveAnimationIndex() const noexcept {
        return activeScene_ ? activeScene_->activeAnimationIndex : -1;
    }

    /** @brief Returns total number of animations loaded in active scene. */
    [[nodiscard]] size_t GetAnimationCount() const noexcept {
        return activeScene_ ? activeScene_->animations.size() : 0;
    }

    /** @brief Sets animation playback state (playing / paused). */
    void SetAnimationPlaying(bool playing) noexcept {
        if (activeScene_)
            activeScene_->animationPlaying = playing;
    }

    /** @brief Queries whether animation playback is currently active. */
    [[nodiscard]] bool IsAnimationPlaying() const noexcept {
        return activeScene_ ? activeScene_->animationPlaying : false;
    }

    /** @brief Focuses camera target and distance onto current selection or scene. */
    void FocusSelection() noexcept;

    /** @brief Frames entire scene AABB. */
    void FrameAll() noexcept;

    /** @brief Selects scene node by index (-1 clears selection). */
    void SelectNodeByIndex(int index) noexcept;
    void SelectNode(std::shared_ptr<scene::SceneNode> node, int index = -1) noexcept;
    void ClearSelection() noexcept {
        selectedNode_ = nullptr;
        selectedNodeIndex_ = -1;
    }
    [[nodiscard]] std::shared_ptr<scene::SceneNode> GetSelectedNode() const noexcept { return selectedNode_; }
    [[nodiscard]] int GetSelectedNodeIndex() const noexcept { return selectedNodeIndex_; }

    /**
     * @brief Ray-pick object under screen coordinate and select it.
     * @return Selected nodeIndex, or -1 if no node was hit.
     */
    int PickNodeAt(float screenX, float screenY, float screenWidth, float screenHeight);

    /** @brief Switches to a glTF camera by index (-1 for default interactive camera). */
    void SelectCamera(int cameraIndex) noexcept;
    void CycleCamera() noexcept;
    [[nodiscard]] int GetCameraCount() const noexcept;
    [[nodiscard]] std::string_view GetCameraName(int index) const noexcept;
    [[nodiscard]] int GetActiveCameraIndex() const noexcept { return activeCameraIndex_; }

    /** @brief Sun position and diurnal cycle live controls. */
    void SetTimeOfDay(float hour) noexcept;
    [[nodiscard]] float GetTimeOfDay() const noexcept { return timeOfDay_; }
    void ToggleDayNightCycle() noexcept { dayNightCycleActive_ = !dayNightCycleActive_; }
    void SetDayNightCycle(bool active) noexcept { dayNightCycleActive_ = active; }
    [[nodiscard]] bool IsDayNightCycleActive() const noexcept { return dayNightCycleActive_; }
    void SetDayNightSpeed(float hoursPerSec) noexcept { dayNightSpeed_ = std::clamp(hoursPerSec, 0.05f, 12.0f); }
    [[nodiscard]] float GetDayNightSpeed() const noexcept { return dayNightSpeed_; }
    void SetSunAzimuthElevation(float azimuthRad, float elevationRad) noexcept;
    [[nodiscard]] float GetSunAzimuth() const noexcept { return sunAzimuth_; }
    [[nodiscard]] float GetSunElevation() const noexcept { return sunElevation_; }
    [[nodiscard]] glm::vec3 GetSunDirection() const noexcept { return sunDir_; }
    void UpdateSunDirection() noexcept;

    [[nodiscard]] bool IsBoundingBoxesEnabled() const noexcept { return showBoundingBoxes_; }
    [[nodiscard]] bool IsQuadtreeBoundsEnabled() const noexcept { return showQuadtreeBounds_; }

    /**
     * @brief Ingests raw file bytes dropped directly onto the viewer window.
     * @param filename Target file name or path.
     * @param data Byte span containing file contents.
     */
    virtual void OnFileDrop(std::string_view filename, std::span<const uint8_t> data);

    /**
     * @brief Parses and activates a 3D scene from an in-memory glTF / GLB buffer.
     * @param data Byte view over binary glTF / GLB asset data.
     * @param baseUri Base directory or URL for resolving external buffers/textures.
     * @return Result indicating success or error string.
     */
    core::Result<void> LoadScene(std::span<const uint8_t> data, std::string_view baseUri);

    /**
     * @brief Loads and activates a 3D model from a local file path, `file://` URI, or `http://`/`https://` URL.
     * @param uri Local path or remote URL to the glTF/GLB model.
     * @return Result indicating success or error string.
     */
    core::Result<void> LoadSceneFromUri(std::string_view uri);

    [[nodiscard]] bool IsRunning() const noexcept { return running_; }
    void RequestClose() noexcept { running_ = false; }

    [[nodiscard]] core::Camera& GetCamera() noexcept { return camera_; }
    [[nodiscard]] core::Gamepad& GetGamepad() noexcept { return gamepad_; }
    [[nodiscard]] core::EventBus& GetEventBus() noexcept { return eventBus_; }
    [[nodiscard]] scene::AssetManager& GetAssetManager() noexcept { return assetManager_; }
    [[nodiscard]] audio::SoundEngine& GetSoundEngine() noexcept { return soundEngine_; }

    /** @brief Registers a composable runtime module (attached on Initialize or immediately if initialized). */
    core::Result<void> RegisterModule(std::shared_ptr<IEngineModule> module);
    /** @brief Detaches and removes a registered runtime module by name. */
    void UnregisterModule(std::string_view name);
    /** @brief Configures fixed-timestep rate in Hz for module `OnFixedUpdate` (0 disables fixed ticks). */
    void SetFixedTimestepHz(float hz) noexcept {
        fixedStepSec_ = (std::isfinite(hz) && hz > 0.0f) ? (1.0f / std::clamp(hz, 1.0f, 1000.0f)) : 0.0f;
        fixedAccumulatorSec_ = 0.0f;
    }
    [[nodiscard]] float GetFixedStepSec() const noexcept { return fixedStepSec_; }

    /** @brief Switches active KTX2 texture transcoding target at runtime and re-uploads loaded KTX2 assets. */
    void SetKtxCompressionTarget(scene::KtxTranscodeTarget target);

    // Internal accessors for advanced users (viewer, EngineImpl). Not part of the public bgl/ API.
    [[nodiscard]] gpu::Context& GetContext() noexcept { return gpuContext_; }
    [[nodiscard]] gpu::PipelineManager& GetPipeline() noexcept { return pipelineManager_; }
    [[nodiscard]] gpu::Skybox& GetSkybox() noexcept { return skybox_; }
    [[nodiscard]] gpu::SpriteRenderer& GetSpriteRenderer() noexcept { return spriteRenderer_; }
    [[nodiscard]] const std::shared_ptr<scene::Scene>& GetScene() const noexcept { return activeScene_; }

    /** @brief Sets default world bounds used by RebuildSpatialIndex(). */
    void SetQuadtreeBounds(const core::AABB& bounds) noexcept { quadtreeWorldBounds_ = bounds; }

    /** @brief Rebuilds the spatial Quadtree covering the world bounds. */
    void RebuildSpatialIndex(std::optional<core::AABB> customBounds = std::nullopt);

    /** @brief Focuses directional shadows within `radius` meters around the camera target (`0` = whole scene). */
    void SetShadowFocusRadius(float radius) noexcept { shadowFocusRadius_ = std::max(0.0f, radius); }

    /** @brief Enqueues a 2D sprite into the frame's swapchain sprite batch. */
    void SubmitSprite(const core::Sprite& sprite) { spriteRenderer_.SubmitSprite(sprite); }
    /** @brief Enqueues a 3D billboard into the frame's HDR transparent pass batch. */
    void SubmitBillboard(const core::Billboard& billboard) { spriteRenderer_.SubmitBillboard(billboard); }

    /** @brief Registers a pluggable GPU render feature (shadow, opaque, transparent, overlay hooks). */
    void AddRenderFeature(std::shared_ptr<gpu::IRenderFeature> feature);
    /** @brief Unregisters a pluggable GPU render feature by name. */
    void RemoveRenderFeature(std::string_view name);
    /** @brief Enables or disables GPU compute frustum culling dispatch prior to rendering. */
    void SetGpuCullerEnabled(bool enabled) noexcept { gpuCullerEnabled_ = enabled; }
    [[nodiscard]] bool IsGpuCullerEnabled() const noexcept { return gpuCullerEnabled_; }
    [[nodiscard]] gpu::GpuParticleSystem& GetGpuParticleSystem() noexcept { return gpuParticles_; }
    [[nodiscard]] const gpu::GpuFrameProfiler& GetGpuFrameProfiler() const noexcept { return gpuProfiler_; }

protected:
    /** @brief Called inside ActivateScene() after currentModelName_ is set. Override for UI sync hooks. */
    virtual void OnSceneActivated(std::string_view sourceUri) { (void)sourceUri; }
    /** @brief Called inside Render() right alongside gpuParticles_.Simulate() so games share the single frame encoder. */
    virtual void OnBeforeGpuSimulate(rhi::CommandEncoder& encoder, float dt) {
        (void)encoder;
        (void)dt;
    }
    /** @brief Called inside RenderShadowPass() while the directional shadow depth pass is open (do NOT bind
     * SceneGlobals!). */
    virtual void OnRenderShadow(rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj) {
        (void)shadowPass;
        (void)lightViewProj;
    }
    /** @brief Called inside Render() right after RenderOpaqueScene in the 4x MSAA HDR pass. */
    virtual void OnRenderOpaque(rhi::RenderPassEncoder& hdrPass, const gpu::FrameView& frameView) {
        (void)hdrPass;
        (void)frameView;
    }
    /** @brief Called inside Render() right before SpriteRenderer::Render3D in the 4x MSAA transparent pass. */
    virtual void OnRenderTransparent(rhi::RenderPassEncoder& transparentPass, const gpu::FrameView& frameView) {
        (void)transparentPass;
        (void)frameView;
    }
    /** @brief Called inside Render() right before the swapchain pass is opened. Override to prepare overlay resources.
     */
    virtual void OnPrepareOverlay() {}
    /** @brief Called inside Render() after tonemapping, with the swapchain pass still open. Override to draw HUD/UI. */
    virtual void OnRenderOverlay(rhi::RenderPassEncoder& swapchainPass) { (void)swapchainPass; }
    /** @brief Called after swapchain/HDR resize finishes (receives drawable pixel dimensions). */
    virtual void OnResize(uint32_t width, uint32_t height) {
        (void)width;
        (void)height;
    }
    /** @brief Called per fixed-timestep substep when `EngineRunConfig::fixedTimestepHz > 0`. */
    virtual void OnFixedUpdate(float fixedDt) { (void)fixedDt; }
    /** @brief Called once per frame inside `EngineCore::Run` prior to `UpdateSimulation`. */
    virtual void OnUpdate(float rawDt, float clampedDt) {
        (void)rawDt;
        (void)clampedDt;
    }
    /** @brief Called once per frame for sanitized `SDL_DROPFILE` / `SDL_DROPTEXT` URIs. */
    virtual void OnFileDropUri(std::string_view sanitizedUri);
#if defined(BGL_PLATFORM_NATIVE)
    /** @brief Called for each native SDL event during `PumpPlatformEvents`. */
    virtual void OnPlatformEvent(const SDL_Event& event) { (void)event; }
#endif

    void HandleWindowResize(uint32_t fallbackW, uint32_t fallbackH);
    void ActivateScene(std::shared_ptr<scene::Scene> scene, std::string_view sourceUri);
    void CacheSceneMetrics();
    void PollShaderHotReload(float deltaTime);

    bool running_{false};
    bool initialized_{false};
    bool sdlInitialized_{false};
    bool loggedFirstFrame_{false};
    bool showBoundingBoxes_{true};
    bool showSelectionBoundingBox_{true};
    bool showQuadtreeBounds_{false};
    bool wireframeMode_{false};

    core::Camera camera_{};
    core::Gamepad gamepad_{};
    gpu::Context gpuContext_{};
    gpu::GpuFrameProfiler gpuProfiler_{};
    gpu::PipelineManager pipelineManager_{};
    gpu::Skybox skybox_{};
    gpu::SpriteRenderer spriteRenderer_{};
    audio::SoundEngine soundEngine_{};
    glm::vec3 prevListenerPos_{0.0f};
    bool hasPrevListenerPos_{false};
    SDL_Window* nativeWindow_{nullptr};
    scene::AssetManager assetManager_{};
    std::unique_ptr<scene::FastGltfLoader> gltfLoader_{nullptr};
    std::shared_ptr<scene::Scene> activeScene_{nullptr};
    float shadowFocusRadius_{0.0f};
    core::AABB quadtreeWorldBounds_{{-140.0f, -30.0f, -140.0f}, {140.0f, 50.0f, 140.0f}};
    std::unique_ptr<scene::Quadtree> quadtree_{nullptr};

    // Selection & Interactivity
    std::shared_ptr<scene::SceneNode> selectedNode_{nullptr};
    int selectedNodeIndex_{-1};

    // Camera Navigation
    int activeCameraIndex_{-1};

    // Sun & Time-of-Day
    float timeOfDay_{14.0f}; // 14:00 (2 PM)
    bool dayNightCycleActive_{false};
    float dayNightSpeed_{1.0f}; // hours per second
    float sunAzimuth_{0.8f};
    float sunElevation_{0.95f};
    glm::vec3 sunDir_{0.35f, 1.0f, 0.25f};

    std::string currentModelName_{"None"};
    size_t totalPrimitives_{0};
    size_t totalVertices_{0};
    size_t totalIndices_{0};
    size_t cachedQuadtreeNodeCount_{0};
    uint64_t lastQuadtreeTransformVersion_{0};
    float hotReloadPollTimer_{0.0f};
    float lastDeltaTime_{0.016f};
    float elapsedTime_{0.0f};
    float fixedStepSec_{0.0f};
    float fixedAccumulatorSec_{0.0f};
    core::EventBus eventBus_{};
    std::vector<std::shared_ptr<IEngineModule>> modules_{};
    std::vector<std::shared_ptr<IEngineModule>> attachedModules_{};
    std::vector<std::shared_ptr<gpu::IRenderFeature>> renderFeatures_{};
    bool gpuCullerEnabled_{false};
    gpu::GpuParticleSystem gpuParticles_{};
    bool clickSoundChecked_{false};
    bool clickSoundAvailable_{false};
    bool isHeadless_{false};
};

} // namespace bgl::engine

#endif // BGL_ENGINE_ENGINECORE_HPP
