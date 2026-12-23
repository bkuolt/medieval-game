/**
 * @file EngineCore.cpp
 * @brief Reusable engine runtime implementation: SDL2/RHI initialization, scene loading,
 *        picking, simulation update, and multi-pass HDR render sequence.
 */
#include "engine/EngineCore.hpp"
#include "core/Log.hpp"
#include "core/NetworkFetcher.hpp"
#include "core/Version.hpp"
#include "engine/InputBackend.hpp"
#include "engine/InputState.hpp"
#include "gpu/ShaderManager.hpp"
#include "scene/RayPicker.hpp"
#include "scene/TextureDecoder.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <numbers>
#include <ranges>

#if defined(BGL_PLATFORM_NATIVE)
#include <SDL2/SDL.h>
#endif

namespace bgl::engine {

void MarkNonOpaqueNonOccluders(scene::Scene& scene) noexcept;

EngineCore::EngineCore() = default;

EngineCore::~EngineCore() {
    Shutdown();
}

core::Result<void> EngineCore::Initialize(const EngineCoreConfig& config) {
    const uint32_t width{config.width};
    const uint32_t height{config.height};
    BGL_LOG_INFO("Initializing {} v{} ({}x{}, backend={}, headless={})...", kEngineName, kEngineVersion, width, height,
                 core::GetBackendTypeName(config.backend), config.headless ? "YES" : "NO");

#if defined(BGL_PLATFORM_NATIVE)
    if (!config.headless) {
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) {
            return std::unexpected(std::string{"Failed to initialize SDL2: "} + SDL_GetError());
        }
        sdlInitialized_ = true;

        const std::string title{config.windowTitle.empty() ? std::string{kEngineName} : config.windowTitle};
        Uint32 winFlags{SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE};
        if (config.fullscreen) {
            winFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        }
        if (config.backend != core::BackendType::WebGpu) {
            winFlags |= SDL_WINDOW_VULKAN;
        }
        SDL_Window* window{SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                            static_cast<int>(width), static_cast<int>(height), winFlags)};
        if (!window && config.backend == core::BackendType::Auto && (winFlags & SDL_WINDOW_VULKAN) != 0u) {
            BGL_LOG_WARN("SDL_CreateWindow with SDL_WINDOW_VULKAN failed ({}); retrying without Vulkan flag",
                         SDL_GetError());
            winFlags &= ~Uint32{SDL_WINDOW_VULKAN};
            window = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      static_cast<int>(width), static_cast<int>(height), winFlags);
        }
        if (!window) {
            const std::string err{SDL_GetError()};
            Shutdown();
            return std::unexpected("Failed to create SDL2 window: " + err);
        }
        nativeWindow_ = window;
        int drawW{static_cast<int>(width)};
        int drawH{static_cast<int>(height)};
#if SDL_VERSION_ATLEAST(2, 26, 0)
        SDL_GetWindowSizeInPixels(window, &drawW, &drawH);
#else
        SDL_GetWindowSize(window, &drawW, &drawH);
#endif
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
        SDL_EventState(SDL_DROPTEXT, SDL_ENABLE);
        BGL_LOG_INFO("Created native SDL2 window {}x{} (drawable {}x{}, fullscreen={}, Drag & Drop enabled)", width,
                     height, drawW, drawH, config.fullscreen ? "YES" : "NO");
    }
#endif

    gpu::ContextConfig cfg{};
    cfg.width = width;
    cfg.height = height;
#if defined(BGL_PLATFORM_NATIVE)
    if (nativeWindow_) {
        int drawW{static_cast<int>(width)};
        int drawH{static_cast<int>(height)};
#if SDL_VERSION_ATLEAST(2, 26, 0)
        SDL_GetWindowSizeInPixels(nativeWindow_, &drawW, &drawH);
#else
        SDL_GetWindowSize(nativeWindow_, &drawW, &drawH);
#endif
        cfg.width = static_cast<uint32_t>(std::max(1, drawW));
        cfg.height = static_cast<uint32_t>(std::max(1, drawH));
    }
#endif
    cfg.sampleCount = std::max(1u, config.sampleCount);
    cfg.backend = config.backend;
    cfg.vsync = config.vsync;
    cfg.enableValidation = config.enableValidation;
    cfg.nativeWindowHandle = nativeWindow_;

    if (auto res{gpuContext_.Initialize(cfg)}; !res) {
        Shutdown();
        return res;
    }
    gpuProfiler_.Initialize(gpuContext_.GetDevicePtr());

    if (auto res = pipelineManager_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetPreferredFormat(),
                                               gpuContext_.GetSampleCount());
        !res) {
        Shutdown();
        return res;
    }

    if (auto rtRes = pipelineManager_.InitializeDesktopRayTracing(gpuContext_.SupportsDesktopRayTracing(),
                                                                  gpuContext_.SupportsBindlessTextures(),
                                                                  gpuContext_.SupportsTimestampQueries());
        !rtRes) {
        BGL_LOG_WARN("Desktop RayTracing disabled: {}", rtRes.error());
    }

    if (auto res{
            skybox_.Initialize(gpuContext_.GetDevicePtr(), gpu::Context::GetHdrFormat(), gpuContext_.GetSampleCount())};
        !res) {
        BGL_LOG_WARN("Could not initialize Atmospheric Skybox: {}", res.error());
    }
    skybox_.SetEnvironmentCubemap(pipelineManager_.GetEnvironmentCubemapView(), pipelineManager_.GetDefaultSampler());

    if (auto spriteRes = spriteRenderer_.Initialize(gpuContext_.GetDevicePtr(), gpu::Context::GetHdrFormat(),
                                                    gpuContext_.GetPreferredFormat(), gpuContext_.GetSampleCount(),
                                                    gpu::Context::GetDepthFormat());
        !spriteRes) {
        BGL_LOG_WARN("Could not initialize SpriteRenderer: {}", spriteRes.error());
    }

    if (auto audioRes{soundEngine_.Initialize()}; !audioRes) {
        BGL_LOG_WARN("3D audio engine disabled: {}", audioRes.error());
    }
    gltfLoader_ = std::make_unique<scene::FastGltfLoader>(assetManager_);

    if (!quadtree_) {
        core::AABB worldBounds;
        worldBounds.minBound = glm::vec3(-100.0f);
        worldBounds.maxBound = glm::vec3(100.0f);
        quadtree_ = std::make_unique<scene::Quadtree>(worldBounds);
    }

    loggedFirstFrame_ = false;
    isHeadless_ = config.headless;
    initialized_ = true;
    running_ = true;
    GetInputState().SetActiveGamepad(&gamepad_);
    for (const auto& mod : modules_) {
        if (mod && std::find(attachedModules_.begin(), attachedModules_.end(), mod) == attachedModules_.end()) {
            if (auto modRes{mod->OnAttach(*this)}; !modRes) {
                BGL_LOG_ERROR("Module '{}' OnAttach failed: {}", mod->Name(), modRes.error());
                Shutdown();
                return modRes;
            }
            attachedModules_.push_back(mod);
        }
    }
    BGL_LOG_INFO("bgl Engine initialized successfully (active RHI: {}).",
                 core::GetBackendTypeName(gpuContext_.GetBackendType()));
    return {};
}

core::Result<void> EngineCore::RegisterModule(std::shared_ptr<IEngineModule> module) {
    if (!module) {
        return std::unexpected("Cannot register null engine module");
    }
    for (const auto& existing : modules_) {
        if (existing && existing->Name() == module->Name()) {
            return std::unexpected("Duplicate engine module name: " + std::string{module->Name()});
        }
    }
    modules_.push_back(module);
    if (initialized_) {
        if (auto res{module->OnAttach(*this)}; !res) {
            modules_.pop_back();
            return res;
        }
        attachedModules_.push_back(std::move(module));
    }
    return {};
}

void EngineCore::UnregisterModule(std::string_view name) {
    for (auto it{attachedModules_.begin()}; it != attachedModules_.end();) {
        if (*it && (*it)->Name() == name) {
            (*it)->OnDetach(*this);
            it = attachedModules_.erase(it);
        } else {
            ++it;
        }
    }
    std::erase_if(modules_, [name](const std::shared_ptr<IEngineModule>& m) { return m && m->Name() == name; });
}

void EngineCore::SyncCameraAndListener() noexcept {
    const float aspect =
        static_cast<float>(gpuContext_.GetWidth()) / std::max(1.0f, static_cast<float>(gpuContext_.GetHeight()));
    camera_.Update(aspect);

    const glm::vec3 camPos{camera_.GetPosition()};
    const glm::vec3 forwardDelta{camera_.GetTarget() - camPos};
    const float forwardLenSq{glm::dot(forwardDelta, forwardDelta)};
    const glm::vec3 forwardDir =
        (forwardLenSq > 1e-8f) ? (forwardDelta / std::sqrt(forwardLenSq)) : glm::vec3{0.0f, 0.0f, -1.0f};
    const float safeDt{std::max(lastDeltaTime_, 0.0005f)};
    const glm::vec3 listenerVel = hasPrevListenerPos_ ? ((camPos - prevListenerPos_) / safeDt) : glm::vec3{0.0f};
    prevListenerPos_ = camPos;
    hasPrevListenerPos_ = true;
    soundEngine_.UpdateListener(camPos, forwardDir, camera_.GetUp(), listenerVel);
}

void EngineCore::AddRenderFeature(std::shared_ptr<gpu::IRenderFeature> feature) {
    if (!feature) {
        return;
    }
    for (const auto& existing : renderFeatures_) {
        if (existing && existing->Name() == feature->Name()) {
            return;
        }
    }
    renderFeatures_.push_back(std::move(feature));
}

void EngineCore::RemoveRenderFeature(std::string_view name) {
    std::erase_if(renderFeatures_,
                  [name](const std::shared_ptr<gpu::IRenderFeature>& f) { return f && f->Name() == name; });
}

void EngineCore::UpdateSimulation(float deltaTime) {
    const float safeDt{std::isfinite(deltaTime) ? std::clamp(deltaTime, 0.0005f, 0.25f) : 0.016f};
    lastDeltaTime_ = safeDt;
    elapsedTime_ += lastDeltaTime_;

    if (fixedStepSec_ > 0.0f && !attachedModules_.empty()) {
        fixedAccumulatorSec_ += safeDt;
        constexpr int kMaxSubsteps{8};
        int steps{0};
        while (fixedAccumulatorSec_ >= fixedStepSec_ && steps < kMaxSubsteps) {
            for (const auto& mod : attachedModules_) {
                if (mod) {
                    mod->OnFixedUpdate(*this, fixedStepSec_);
                }
            }
            fixedAccumulatorSec_ -= fixedStepSec_;
            ++steps;
        }
        if (steps == kMaxSubsteps && fixedAccumulatorSec_ >= fixedStepSec_) {
            fixedAccumulatorSec_ = std::fmod(fixedAccumulatorSec_, fixedStepSec_);
        }
    }

    for (const auto& mod : attachedModules_) {
        if (mod) {
            mod->OnUpdate(*this, safeDt);
        }
    }
    eventBus_.DispatchQueued();

    PollShaderHotReload(safeDt);

    if (activeScene_) {
        activeScene_->UpdateDirty();
        activeScene_->UpdateAnimation(safeDt);
        if (quadtree_ && activeScene_->transformVersion_ != lastQuadtreeTransformVersion_) {
            quadtree_->Refit(true);
            cachedQuadtreeNodeCount_ = quadtree_->GetNodeCount();
            lastQuadtreeTransformVersion_ = activeScene_->transformVersion_;
        }
        for (auto& entry : activeScene_->audioEmitters.Entries()) {
            if (entry.nodeIndex < 0 || static_cast<size_t>(entry.nodeIndex) >= activeScene_->allNodes.size()) {
                continue;
            }
            const auto& node{activeScene_->allNodes[static_cast<size_t>(entry.nodeIndex)]};
            if (!node || !node->active) {
                continue;
            }
            const glm::vec3 pos{glm::vec3{node->worldTransform[3]}};
            if (!entry.component.started && entry.component.autoPlay) {
                entry.component.started = true;
                (void)soundEngine_.PlaySound3D(entry.component.soundId, entry.component.filePath, pos,
                                               entry.component.loop, audio::AudioBus::Ambience);
                soundEngine_.SetVolume(entry.component.soundId, entry.component.volume);
                soundEngine_.SetPitch(entry.component.soundId, entry.component.pitch);
                soundEngine_.SetEmitterSpatialParams(entry.component.soundId,
                                                     audio::AudioSpatialParams{
                                                         .minDistance = entry.component.minDistance,
                                                         .maxDistance = entry.component.maxDistance,
                                                         .rolloff = entry.component.rolloff,
                                                         .dopplerFactor = entry.component.dopplerFactor,
                                                     });
                entry.component.prevWorldPos = pos;
                entry.component.hasPrevPos = true;
            } else if (entry.component.started) {
                soundEngine_.SetEmitterPosition(entry.component.soundId, pos);
                if (entry.component.hasPrevPos) {
                    const glm::vec3 vel{(pos - entry.component.prevWorldPos) / std::max(safeDt, 0.0005f)};
                    soundEngine_.SetEmitterVelocity(entry.component.soundId, vel);
                }
                entry.component.prevWorldPos = pos;
                entry.component.hasPrevPos = true;
            }
        }
    }

    soundEngine_.Update(safeDt);

    pipelineManager_.AdvanceWeatherTime(safeDt);
    pipelineManager_.UpdateAutoLod(safeDt);
    if (dayNightCycleActive_) {
        SetTimeOfDay(timeOfDay_ + dayNightSpeed_ * safeDt);
    }

    SyncCameraAndListener();
}

void EngineCore::Render() {
    if (!running_) {
        spriteRenderer_.ResetFrame();
        return;
    }

    struct SpriteResetGuard {
        gpu::SpriteRenderer& renderer;
        ~SpriteResetGuard() { renderer.ResetFrame(); }
    } spriteResetGuard{spriteRenderer_};

    SyncCameraAndListener();

    if (!gpuContext_.PrepareFrame()) {
        return;
    }

    const glm::mat4 vp{camera_.GetViewProjectionMatrix()};
    const glm::vec3 camPos{camera_.GetPosition()};
    const glm::vec3 sunDir{sunDir_};

    if (activeScene_ && pipelineManager_.IsPathTracingActive()) {
        pipelineManager_.RenderPathTracePass(gpuContext_.GetCommandEncoder(), *activeScene_,
                                             gpuContext_.GetHdrResolveView(), vp, camPos, sunDir,
                                             gpuContext_.GetWidth(), gpuContext_.GetHeight());
        pipelineManager_.PreparePostProcessPass(gpuContext_.GetCommandEncoder(), gpuContext_.GetHdrResolveView(),
                                                nullptr, 1u, vp, camera_.GetProjectionMatrix(), camPos, sunDir,
                                                skybox_.GetRotation(), gpuContext_.GetWidth(), gpuContext_.GetHeight(),
                                                lastDeltaTime_, elapsedTime_);
        OnPrepareOverlay();
        rhi::RenderPassEncoder swapchainPass{gpuContext_.BeginSwapchainPass()};
        if (!swapchainPass) {
            gpuContext_.AbortFrame();
            return;
        }
        pipelineManager_.RenderTonemapPass(swapchainPass, gpuContext_.GetHdrResolveView(), vp, camPos, sunDir,
                                           skybox_.GetRotation(), gpuContext_.GetWidth(), gpuContext_.GetHeight());
        spriteRenderer_.Render2D(swapchainPass, gpuContext_.GetWidth(), gpuContext_.GetHeight());
        OnRenderOverlay(swapchainPass);
        gpuContext_.EndFrame(swapchainPass);
        pipelineManager_.PollRayTracingTimestamps();
        return;
    }

    const gpu::FrameView frameView{
        .viewProj = vp,
        .cameraPos = camPos,
        .viewMatrix = camera_.GetViewMatrix(),
        .projMatrix = camera_.GetProjectionMatrix(),
        .viewportW = gpuContext_.GetWidth(),
        .viewportH = gpuContext_.GetHeight(),
        .zNear = camera_.GetNearPlane(),
        .zFar = camera_.GetFarPlane(),
    };

    // 0. Compute GPU Frustum Culling (when enabled) + RT Pre-Pass or Directional Shadow Map Pre-Pass
    if (activeScene_) {
        if (gpuCullerEnabled_ && pipelineManager_.GetGpuCuller().IsInitialized() &&
            pipelineManager_.GetGpuCuller().GetPrimitiveCount() > 0) {
            pipelineManager_.GetGpuCuller().Dispatch(gpuContext_.GetCommandEncoder(),
                                                     core::Frustum::FromViewProjection(vp));
        }
        pipelineManager_.EnsureOpaqueCopyTexture(gpuContext_.GetWidth(), gpuContext_.GetHeight());
        pipelineManager_.RenderRayTracingPrePass(gpuContext_.GetCommandEncoder(), *activeScene_, frameView, sunDir,
                                                 quadtree_.get());
        if (!pipelineManager_.IsRtShadowsActive()) {
            if (shadowFocusRadius_ > 1.0f) {
                pipelineManager_.SetShadowFocusRegion(camera_.GetTarget(), shadowFocusRadius_);
            }
            pipelineManager_.RenderShadowPass(
                gpuContext_.GetCommandEncoder(), *activeScene_, sunDir, quadtree_.get(),
                [this](rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj) {
                    OnRenderShadow(shadowPass, lightViewProj);
                    for (const auto& feat : renderFeatures_) {
                        if (feat) {
                            feat->OnShadowPass(shadowPass, lightViewProj);
                        }
                    }
                });
        }
    }

    if (gpuParticles_.IsInitialized()) {
        gpuParticles_.Simulate(gpuContext_.GetCommandEncoder(), lastDeltaTime_);
    }
    OnBeforeGpuSimulate(gpuContext_.GetCommandEncoder(), lastDeltaTime_);

    gpuProfiler_.BeginFrame();
    rhi::RenderPassEncoder hdrPass{gpuContext_.BeginFrame(gpuProfiler_.BeginPass("Opaque"))};
    if (!hdrPass) {
        gpuContext_.AbortFrame();
        return;
    }

    if (activeScene_) {
        // 1. Hardware 4x MSAA Opaque/Masked PBR Pass (RGBA16Float + 16x Aniso + Quadtree Frustum Culling)
        pipelineManager_.RenderOpaqueScene(hdrPass, *activeScene_, frameView, wireframeMode_, quadtree_.get());
        if (!loggedFirstFrame_) {
            loggedFirstFrame_ = true;
            BGL_LOG_DEBUG("Frame 1 Render Diagnostic: {} visible primitives rendered ({} occluded by Hi-Z)",
                          pipelineManager_.GetVisiblePrimitiveCount(), pipelineManager_.GetOccludedPrimitiveCount());
        }
    }
    OnRenderOpaque(hdrPass, frameView);
    for (const auto& feat : renderFeatures_) {
        if (feat) {
            feat->OnOpaquePass(hdrPass, frameView);
        }
    }

    // 2. Procedural Atmospheric Skybox (rendered before opaque snapshot so glass refracts the skybox)
    skybox_.Render(hdrPass, vp, camPos, sunDir, pipelineManager_.GetSolarElevationFactor(),
                   static_cast<uint32_t>(pipelineManager_.GetWeatherMode()), pipelineManager_.GetWeatherIntensity());

    // 3. Snapshot Opaque + Skybox HDR Resolve -> OpaqueColorCopyTexture only if transparent/transmissive items or game
    //    effects (e.g. water refraction) need it; otherwise keep a single HDR render pass without resolve+load
    //    overhead.
    rhi::RenderPassEncoder transparentPass{};
    const bool featureNeedsSnapshot{
        std::ranges::any_of(renderFeatures_, [](const auto& f) { return f && f->NeedsOpaqueSnapshot(); })};
    const bool needsSnapshot{activeScene_ && (pipelineManager_.HasTransmissiveItems() ||
                                              pipelineManager_.IsOpaqueSnapshotEnabled() || featureNeedsSnapshot)};
    if (needsSnapshot) {
        gpuContext_.SnapshotOpaqueToCopy(hdrPass, pipelineManager_.GetOpaqueColorCopyTexture(),
                                         pipelineManager_.GetOpaqueCopyWidth(), pipelineManager_.GetOpaqueCopyHeight());
        pipelineManager_.GenerateOpaqueCopyMips(gpuContext_.GetCommandEncoder());
        // Pre-linearize opaque depth once before transparent pass for Soft-Particles (zero GPU hazard!)
        pipelineManager_.GetPostProcessPass().PreLinearizeDepth(
            gpuContext_.GetCommandEncoder(), gpuContext_.GetDepthReadView(), gpuContext_.GetSampleCount(),
            camera_.GetProjectionMatrix(), gpuContext_.GetWidth(), gpuContext_.GetHeight());
        transparentPass = gpuContext_.OpenTransparentPass(gpuProfiler_.BeginPass("Transparent"));
        if (!transparentPass) {
            gpuContext_.AbortFrame();
            return;
        }
    } else {
        transparentPass = std::move(hdrPass);
    }

    if (gpuParticles_.IsInitialized()) {
        gpuParticles_.SetLinearDepthView(pipelineManager_.GetPostProcessPass().GetLinearDepthView());
    }

    if (activeScene_) {
        pipelineManager_.RenderTransparentScene(transparentPass, *activeScene_, vp, wireframeMode_);

        // 4. Batch & Flush 3D Wireframe Bounding Boxes (Gold/Cyan) and Quadtree Bounds (Emerald) in a single draw call
        if (showBoundingBoxes_) {
            pipelineManager_.BatchSceneAABBs(*activeScene_, true, true);
        }
        if (showQuadtreeBounds_ && quadtree_) {
            pipelineManager_.BatchQuadtreeBounds(*quadtree_);
        }
        if (showSelectionBoundingBox_ && selectedNode_ &&
            selectedNode_->worldAABB.minBound.x <= selectedNode_->worldAABB.maxBound.x) {
            pipelineManager_.AppendAABBLines(selectedNode_->worldAABB, glm::vec4{1.0f, 0.72f, 0.05f, 1.0f});
        }
        if (showBoundingBoxes_ || (showQuadtreeBounds_ && quadtree_) || (showSelectionBoundingBox_ && selectedNode_)) {
            pipelineManager_.FlushAABBLines(transparentPass, vp);
        }
    }

    // 5. Render depth-tested / additive HDR 3D billboards, then end HDR MSAA pass for RT reflections, outline &
    // post-process
    OnRenderTransparent(transparentPass, frameView);
    for (const auto& feat : renderFeatures_) {
        if (feat) {
            feat->OnTransparentPass(transparentPass, frameView);
        }
    }
    if (gpuParticles_.IsInitialized()) {
        gpuParticles_.Render(transparentPass, vp, camera_.GetRight(), camera_.GetUp());
    }
    spriteRenderer_.Render3D(transparentPass, vp, camPos, camera_.GetViewMatrix());
    gpuContext_.FinishHdrPass(transparentPass);

    if (activeScene_) {
        pipelineManager_.RenderRayTracingPostOpaque(gpuContext_.GetCommandEncoder(), gpuContext_.GetHdrResolveView(),
                                                    vp, camPos, sunDir, gpuContext_.GetWidth(), gpuContext_.GetHeight(),
                                                    activeScene_.get());
    }

    if (activeScene_ && selectedNode_) {
        pipelineManager_.RenderSelectionOutline(gpuContext_.GetCommandEncoder(), *activeScene_, selectedNode_.get(), vp,
                                                gpuContext_.GetHdrResolveView(), gpuContext_.GetWidth(),
                                                gpuContext_.GetHeight());
    }

    // 6. Execute pre-swapchain GPU passes (Depth Linearize, GTAO, 5-Mip Bloom + UI Backdrop, Auto-Exposure,
    // Tonemap->LDR)
    pipelineManager_.PreparePostProcessPass(
        gpuContext_.GetCommandEncoder(), gpuContext_.GetHdrResolveView(), gpuContext_.GetDepthReadView(),
        gpuContext_.GetSampleCount(), vp, camera_.GetProjectionMatrix(), camPos, sunDir, skybox_.GetRotation(),
        gpuContext_.GetWidth(), gpuContext_.GetHeight(), lastDeltaTime_, elapsedTime_);

    OnPrepareOverlay();
    for (const auto& feat : renderFeatures_) {
        if (feat) {
            feat->OnPrepareOverlay();
        }
    }

    // 7. Open Swapchain pass (1x), finish FXAA / Tonemap, and draw HUD + retained UI crisp on top
    rhi::RenderPassEncoder swapchainPass{gpuContext_.BeginSwapchainPass(gpuProfiler_.BeginPass("Swapchain"))};
    if (!swapchainPass) {
        gpuContext_.AbortFrame();
        return;
    }

    pipelineManager_.RenderTonemapPass(swapchainPass, gpuContext_.GetHdrResolveView(),
                                       camera_.GetViewProjectionMatrix(), camera_.GetPosition(), sunDir,
                                       skybox_.GetRotation(), gpuContext_.GetWidth(), gpuContext_.GetHeight());

    spriteRenderer_.Render2D(swapchainPass, gpuContext_.GetWidth(), gpuContext_.GetHeight());
    OnRenderOverlay(swapchainPass);
    for (const auto& feat : renderFeatures_) {
        if (feat) {
            feat->OnOverlayPass(swapchainPass);
        }
    }

    swapchainPass.End();
    gpuProfiler_.ResolveFrame(gpuContext_.GetCommandEncoder());
    gpuContext_.EndFrame(swapchainPass);
    gpuProfiler_.PollReadback();
    pipelineManager_.PollRayTracingTimestamps();
}

void EngineCore::Shutdown() {
    ClearSelection();
    if (GetInputState().ActiveGamepad() == &gamepad_) {
        GetInputState().SetActiveGamepad(nullptr);
    }
    const bool hadActiveState = initialized_ || sdlInitialized_ || nativeWindow_ != nullptr ||
                                gpuContext_.IsInitialized() || soundEngine_.IsInitialized() || activeScene_ != nullptr;

    for (auto it{attachedModules_.rbegin()}; it != attachedModules_.rend(); ++it) {
        if (*it) {
            (*it)->OnDetach(*this);
        }
    }
    attachedModules_.clear();
    eventBus_.Clear();

    renderFeatures_.clear();
    gpuParticles_.Shutdown();
    gpuProfiler_.Shutdown();
    activeScene_.reset();
    quadtree_.reset();
    gltfLoader_.reset();
    assetManager_.Clear();
    spriteRenderer_.Shutdown();
    skybox_.Shutdown();
    pipelineManager_.Shutdown();
    soundEngine_.Shutdown();
    gpuContext_.Shutdown();
#if defined(BGL_PLATFORM_NATIVE)
    if (nativeWindow_) {
        SDL_DestroyWindow(nativeWindow_);
        nativeWindow_ = nullptr;
    }
    if (sdlInitialized_) {
        SDL_Quit();
        sdlInitialized_ = false;
    }
#endif
    initialized_ = false;
    running_ = false;
    loggedFirstFrame_ = false;
    isHeadless_ = false;
    clickSoundChecked_ = false;
    clickSoundAvailable_ = false;
    if (hadActiveState) {
        BGL_LOG_INFO("bgl Engine shutdown completed cleanly.");
    }
}

void EngineCore::HandleWindowResize(uint32_t fallbackW, uint32_t fallbackH) {
    uint32_t w{std::max<uint32_t>(1u, fallbackW)};
    uint32_t h{std::max<uint32_t>(1u, fallbackH)};
#if defined(BGL_PLATFORM_NATIVE)
    if (nativeWindow_) {
        int drawW{static_cast<int>(w)};
        int drawH{static_cast<int>(h)};
#if SDL_VERSION_ATLEAST(2, 26, 0)
        SDL_GetWindowSizeInPixels(nativeWindow_, &drawW, &drawH);
#else
        SDL_GetWindowSize(nativeWindow_, &drawW, &drawH);
#endif
        if (drawW > 0 && drawH > 0) {
            w = static_cast<uint32_t>(drawW);
            h = static_cast<uint32_t>(drawH);
        }
    }
#endif
    if (w == gpuContext_.GetWidth() && h == gpuContext_.GetHeight()) {
        return;
    }
    gpuContext_.Resize(w, h);
    pipelineManager_.GetPostProcessPass().InvalidateBindGroup();
    OnResize(w, h);
}

void EngineCore::OnFileDropUri(std::string_view sanitizedUri) {
    if (auto loadRes{LoadSceneFromUri(sanitizedUri)}; !loadRes) {
        BGL_LOG_ERROR("Failed to load dropped asset/URL '{}': {}", core::SanitizeForLog(sanitizedUri),
                      core::SanitizeForLog(loadRes.error()));
    }
}

bool EngineCore::PumpPlatformEvents(float dt, ui::UiInputState* optionalUiInput) {
    if (!running_) {
        return false;
    }
    const float safeDt{(std::isfinite(dt) && dt > 0.0f) ? dt : 0.016f};
#if defined(BGL_PLATFORM_NATIVE)
    BeginInputFrame();
    std::string pendingDropUri{};
    if (nativeWindow_) {
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            FeedSdlEvent(event);
            if (optionalUiInput) {
                FeedUiSdlEvent(event, *optionalUiInput);
            }
            if (event.type == SDL_QUIT) {
                RequestClose();
                OnPlatformEvent(event);
                return false;
            }
            if (event.type == SDL_WINDOWEVENT && (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                                                  event.window.event == SDL_WINDOWEVENT_RESIZED)) {
                const uint32_t fw{static_cast<uint32_t>(std::max(1, static_cast<int>(event.window.data1)))};
                const uint32_t fh{static_cast<uint32_t>(std::max(1, static_cast<int>(event.window.data2)))};
                HandleWindowResize(fw, fh);
            } else if (event.type == SDL_DROPFILE || event.type == SDL_DROPTEXT) {
                if (char* droppedStr{event.drop.file}) {
                    const std::string sanitized{core::NetworkFetcher::SanitizeUri(droppedStr)};
                    if (!sanitized.empty()) {
                        pendingDropUri = sanitized;
                    }
                    SDL_free(droppedStr);
                }
            }
            OnPlatformEvent(event);
            if (!running_) {
                return false;
            }
        }
        if (!pendingDropUri.empty()) {
            OnFileDropUri(pendingDropUri);
        }
    }
    SyncKeyboardState();
    gamepad_.Update(safeDt);
#else
    (void)optionalUiInput;
    (void)safeDt;
#endif
    return running_;
}

core::Result<void> EngineCore::SaveScreenshot(std::string_view outputPath) {
    if (outputPath.empty()) {
        return std::unexpected("Screenshot output path cannot be empty");
    }
    auto rgbaRes{gpuContext_.ReadbackHeadlessRGBA8()};
    if (!rgbaRes) {
        return std::unexpected("Screenshot readback failed: " + rgbaRes.error());
    }
    const uint32_t w{gpuContext_.GetWidth()};
    const uint32_t h{gpuContext_.GetHeight()};
    auto saveRes{scene::TextureDecoder::SavePNG(outputPath, *rgbaRes, w, h)};
    if (!saveRes) {
        return saveRes;
    }
    BGL_LOG_INFO("Saved headless screenshot to '{}' ({}x{})", outputPath, w, h);
    return {};
}

core::Result<std::shared_ptr<core::SpriteTexture>> EngineCore::LoadSpriteTexture(std::string_view pathOrUrl,
                                                                                 bool nearestFilter) {
    if (pathOrUrl.empty()) {
        return std::unexpected("Sprite texture path or URL cannot be empty");
    }
    auto bytesRes{core::NetworkFetcher::FetchSync(pathOrUrl)};
    if (!bytesRes) {
        return std::unexpected(bytesRes.error());
    }
    return LoadSpriteTexture(*bytesRes, pathOrUrl, nearestFilter);
}

core::Result<std::shared_ptr<core::SpriteTexture>> EngineCore::LoadSpriteTexture(std::span<const uint8_t> data,
                                                                                 std::string_view formatHint,
                                                                                 bool nearestFilter) {
    if (data.empty()) {
        return std::unexpected("Sprite texture byte buffer cannot be empty");
    }
    if (scene::TextureDecoder::IsKtx2Data(data)) {
        auto rgbaRes{scene::TextureDecoder::DecodeKTX2(data, scene::KtxTranscodeTarget::Rgba32)};
        if (!rgbaRes) {
            return std::unexpected(rgbaRes.error());
        }
        auto tex{core::SpriteTexture::FromRGBA8(rgbaRes->rgbaData, rgbaRes->width, rgbaRes->height, nearestFilter, true)};
        if (!tex) {
            return std::unexpected("Decoded KTX2 sprite texture has invalid dimensions");
        }
        return tex;
    }
    auto imgRes{scene::TextureDecoder::DecodeAuto(data, formatHint)};
    if (!imgRes) {
        return std::unexpected(imgRes.error());
    }
    auto tex{core::SpriteTexture::FromRGBA8(imgRes->rgbaData, imgRes->width, imgRes->height, nearestFilter, true)};
    if (!tex) {
        return std::unexpected("Decoded sprite texture has invalid dimensions");
    }
    return tex;
}

int EngineCore::Run(const EngineRunConfig& runCfg) {
    using Clock = std::chrono::steady_clock;
    auto prevTime{Clock::now()};
    uint64_t frames{0};
    double fixedAccum{0.0};
    const double fixedDt{(std::isfinite(runCfg.fixedTimestepHz) && runCfg.fixedTimestepHz > 0.0f)
                             ? (1.0 / static_cast<double>(std::clamp(runCfg.fixedTimestepHz, 1.0f, 1000.0f)))
                             : 0.0};
    const double maxDt{static_cast<double>(std::clamp(runCfg.maxFrameDtSec, 0.001f, 0.5f))};

    while (IsRunning()) {
        const auto now{Clock::now()};
        const double rawDt{(isHeadless_ && runCfg.lockHeadlessDtTo60Hz)
                               ? (1.0 / 60.0)
                               : std::min(maxDt, std::chrono::duration<double>(now - prevTime).count())};
        prevTime = now;
        const float rawDtF{static_cast<float>(std::max(rawDt, 0.0005))};
        const float clampedDt{std::clamp(rawDtF, 0.0005f, static_cast<float>(maxDt))};

        if (!PumpPlatformEvents(clampedDt, runCfg.uiInput)) {
            break;
        }
        if (fixedDt > 0.0) {
            fixedAccum += rawDt;
            constexpr int kMaxSubsteps{8};
            int steps{0};
            while (fixedAccum >= fixedDt && steps < kMaxSubsteps) {
                OnFixedUpdate(static_cast<float>(fixedDt));
                fixedAccum -= fixedDt;
                ++steps;
            }
            if (steps == kMaxSubsteps && fixedAccum > fixedDt) {
                fixedAccum = 0.0;
            }
        }
        OnUpdate(rawDtF, clampedDt);
        if (!IsRunning()) {
            break;
        }
        if (runCfg.autoStepSimulation) {
            UpdateSimulation(clampedDt);
        }
        Render();
        ++frames;
        if (runCfg.maxFrames > 0 && frames >= runCfg.maxFrames) {
            break;
        }
    }

    if (!runCfg.screenshotPath.empty()) {
        if (auto res{SaveScreenshot(runCfg.screenshotPath)}; !res) {
            BGL_LOG_ERROR("{}", res.error());
            return 1;
        }
    }
    return 0;
}

void EngineCore::RebuildSpatialIndex(std::optional<core::AABB> customBounds) {
    if (!activeScene_) {
        return;
    }
    core::AABB bounds{customBounds.value_or(quadtreeWorldBounds_)};
    if (activeScene_->sceneAABB.IsValid()) {
        bounds.Expand(activeScene_->sceneAABB);
    }
    MarkNonOpaqueNonOccluders(*activeScene_);
    quadtree_ = std::make_unique<scene::Quadtree>(bounds);
    quadtree_->InsertNodes(activeScene_->rootNodes);
    cachedQuadtreeNodeCount_ = quadtree_->GetNodeCount();
    lastQuadtreeTransformVersion_ = activeScene_->transformVersion_;
    if (pipelineManager_.IsInitialized()) {
        pipelineManager_.GetGpuCuller().UploadSceneBounds(*activeScene_);
    }
}

void EngineCore::PollShaderHotReload(float deltaTime) {
#if defined(BGL_PLATFORM_NATIVE)
    hotReloadPollTimer_ += deltaTime;
    if (hotReloadPollTimer_ < 0.25f) {
        return;
    }
    hotReloadPollTimer_ = 0.0f;

    const auto modified{gpu::ShaderManager::Instance().PollModifiedShaders()};
    if (modified.empty()) {
        return;
    }

    if (std::ranges::find(modified, std::string{"skybox.wgsl"}) != modified.end()) {
        if (auto res{skybox_.ReloadShader()}; !res) {
            BGL_LOG_ERROR("WGSL hot-reload failed for skybox.wgsl: {}", res.error());
        } else {
            BGL_LOG_INFO("WGSL hot-reloaded: skybox.wgsl");
        }
    }
    if (std::ranges::find(modified, std::string{"sprite.wgsl"}) != modified.end()) {
        if (auto res{spriteRenderer_.ReloadShader()}; !res) {
            BGL_LOG_ERROR("WGSL hot-reload failed for sprite.wgsl: {}", res.error());
        } else {
            BGL_LOG_INFO("WGSL hot-reloaded: sprite.wgsl");
        }
    }
    if (auto res{pipelineManager_.ReloadShaders(modified)}; !res) {
        BGL_LOG_ERROR("WGSL hot-reload failed for pipeline shaders: {}", res.error());
    } else {
        BGL_LOG_INFO("WGSL hot-reloaded pipeline shaders cleanly.");
    }
#else
    (void)deltaTime;
#endif
}

} // namespace bgl::engine
