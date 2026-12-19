/**
 * @file MedievalApp.cpp
 * @brief Implementation of the native SDL2 MedievalApp prototype runtime (P01).
 */
#include "MedievalApp.hpp"
#include "core/Log.hpp"
#include "engine/InputBackend.hpp"
#include "gpu/ShaderManager.hpp"
#include <SDL2/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>

namespace medieval {

namespace {

std::filesystem::path ResolveShaderDirectory() {
    namespace fs = std::filesystem;
    const fs::path direct{"engine/src/gpu/shaders"};
    if (fs::exists(direct)) {
        return direct;
    }
    const fs::path parent{"../engine/src/gpu/shaders"};
    if (fs::exists(parent)) {
        return parent;
    }
    return direct;
}

} // namespace

MedievalApp::MedievalApp() = default;

MedievalApp::~MedievalApp() {
    Shutdown();
}

bgl::core::Result<void> MedievalApp::Initialize(const MedievalAppConfig& config) {
    appConfig_ = config;

    bgl::gpu::ShaderManager::Instance().SetShaderDirectory(ResolveShaderDirectory());

    bgl::engine::EngineCoreConfig coreCfg{};
    coreCfg.width = config.width;
    coreCfg.height = config.height;
    coreCfg.windowTitle = "Dorf & Stein — Prototyp v0.1";
    coreCfg.backend = config.backend;
    coreCfg.headless = config.headless;
    coreCfg.enableValidation = config.enableValidation;

    if (auto res{EngineCore::Initialize(coreCfg)}; !res) {
        return res;
    }

    // Configure lighting and LOD defaults for the diorama prototype.
    pipelineManager_.SetEnvironmentPreset(bgl::gpu::EnvironmentPreset::MediterraneanCourtyard);
    pipelineManager_.SetLodEnabled(true);
    pipelineManager_.SetAutoLodEnabled(true);
    SetSunAzimuthElevation(glm::radians(42.0f), glm::radians(40.0f));
    SetTimeOfDay(13.5f);
    showBoundingBoxes_ = false;

    if (auto uiRes{hudUi_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetPreferredFormat(), 1)}; !uiRes) {
        BGL_LOG_WARN("UiContext initialization failed (continuing without HUD): {}", uiRes.error());
    } else {
        hudUi_.SetAccentColor(glm::vec3{0.85f, 0.62f, 0.22f});
        uiInitialized_ = true;
    }

    prefabs_ = std::make_unique<render::PrefabRegistry>(assetManager_);
    SetupPrototypeScene();

    // Prime camera matrices immediately for the first frame.
    sim::RtsInputState zeroIn{};
    UpdateRtsCamera(1.0f, zeroIn);
    SyncCameraAndListener();

    return {};
}

void MedievalApp::SetupPrototypeScene() {
    auto masterScene{std::make_shared<bgl::scene::Scene>()};

    if (auto res{prefabs_->LoadPrefab("bakery", "game/assets/models/gebaeude/bakery.glb")}; !res) {
        BGL_LOG_ERROR("{}", res.error());
    } else if (auto inst{prefabs_->InstantiatePrefab("bakery", *masterScene, glm::vec3{0.0f, 0.0f, 0.0f}, 0.0f, 1.0f,
                                                      "bakery_01")};
               !inst) {
        BGL_LOG_ERROR("{}", inst.error());
    }

    if (auto res{prefabs_->LoadPrefab("villager", "game/assets/models/charaktere/villager.glb")}; !res) {
        BGL_LOG_ERROR("{}", res.error());
    } else if (auto inst{prefabs_->InstantiatePrefab("villager", *masterScene, glm::vec3{3.6f, 0.0f, 3.2f},
                                                      glm::radians(-40.0f), 1.0f, "villager_01")};
               !inst) {
        BGL_LOG_ERROR("{}", inst.error());
    }

    activeScene_ = std::move(masterScene);
    activeScene_->Update();
    pipelineManager_.PrepareScene(*activeScene_);
    CacheSceneMetrics();
    RebuildSpatialIndex();

    BGL_LOG_INFO("P01 prototype scene ready ({} root nodes, {} primitives, {} vertices).",
                 activeScene_->rootNodes.size(), totalPrimitives_, totalVertices_);
}

int MedievalApp::Run() {
    using Clock = std::chrono::steady_clock;
    auto prevTime{Clock::now()};

    while (IsRunning()) {
        const auto now{Clock::now()};
        const float rawDt{std::chrono::duration<float>(now - prevTime).count()};
        prevTime = now;
        const float dt{std::isfinite(rawDt) ? std::clamp(rawDt, 0.0005f, 0.1f) : 0.016f};

        sim::RtsInputState input{};
        PollInput(dt, input);

        if (uiInitialized_) {
            hudUi_.Update(dt, gpuContext_.GetWidth(), gpuContext_.GetHeight(), uiInput_);
        }

        if (input.escapePressed) {
            RequestClose();
            break;
        }

        if (!uiInitialized_ || !hudUi_.WantsKeyboard()) {
            UpdateRtsCamera(dt, input);
        }

        UpdateSimulation(dt);
        Render();

        ++frameCount_;
        if (appConfig_.maxFrames > 0 && frameCount_ >= appConfig_.maxFrames) {
            break;
        }
    }

    return 0;
}

void MedievalApp::PollInput(float /*dt*/, sim::RtsInputState& outInput) {
    if (appConfig_.headless) {
        return;
    }

    uiInput_.BeginFrame();

    SDL_Event ev{};
    while (SDL_PollEvent(&ev)) {
        if (uiInitialized_) {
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
                }
                break;
            case SDL_MOUSEMOTION:
                outInput.mouseScreenPx = {static_cast<float>(ev.motion.x), static_cast<float>(ev.motion.y)};
                outInput.mouseDeltaPx += glm::vec2{static_cast<float>(ev.motion.xrel), static_cast<float>(ev.motion.yrel)};
                if (lmbDownPrev_ && glm::length(outInput.mouseScreenPx - lmbDownPosPx_) >= 5.0f) {
                    lmbDragged_ = true;
                }
                break;
            case SDL_MOUSEWHEEL:
                outInput.wheelDelta += static_cast<float>(ev.wheel.y);
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    lmbDownPrev_ = true;
                    lmbDragged_ = false;
                    lmbDownPosPx_ = {static_cast<float>(ev.button.x), static_cast<float>(ev.button.y)};
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    if (lmbDownPrev_ && !lmbDragged_ && (!uiInitialized_ || !hudUi_.WantsMouse())) {
                        outInput.lmbClicked = true;
                    }
                    lmbDownPrev_ = false;
                } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                    if (!uiInitialized_ || !hudUi_.WantsMouse()) {
                        outInput.rmbClicked = true;
                    }
                }
                break;
            case SDL_KEYDOWN:
                if (ev.key.repeat == 0) {
                    if (ev.key.keysym.sym == SDLK_ESCAPE) {
                        outInput.escapePressed = true;
                    } else if (ev.key.keysym.sym == SDLK_r) {
                        outInput.rotateBuildingPressed = true;
                    } else if (ev.key.keysym.sym == SDLK_b) {
                        outInput.buildMenuPressed = true;
                    } else if (ev.key.keysym.sym == SDLK_F3) {
                        outInput.debugPressed = true;
                    } else if (ev.key.keysym.sym == SDLK_SPACE) {
                        outInput.pausePressed = true;
                    }
                }
                break;
            default:
                break;
        }
    }

    int mouseX{0};
    int mouseY{0};
    const Uint32 mouseMask{SDL_GetMouseState(&mouseX, &mouseY)};
    outInput.mouseScreenPx = {static_cast<float>(mouseX), static_cast<float>(mouseY)};
    const float w{std::max(1.0f, static_cast<float>(gpuContext_.GetWidth()))};
    const float h{std::max(1.0f, static_cast<float>(gpuContext_.GetHeight()))};
    outInput.mouseNdc = {(outInput.mouseScreenPx.x / w) * 2.0f - 1.0f,
                         1.0f - (outInput.mouseScreenPx.y / h) * 2.0f};

    if (!uiInitialized_ || !hudUi_.WantsMouse()) {
        outInput.lmbDown = (mouseMask & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
        outInput.rmbDown = (mouseMask & SDL_BUTTON(SDL_BUTTON_RIGHT)) != 0;
        outInput.mmbDown = (mouseMask & SDL_BUTTON(SDL_BUTTON_MIDDLE)) != 0;
    } else {
        outInput.wheelDelta = 0.0f;
    }

    const Uint8* keys{SDL_GetKeyboardState(nullptr)};
    if (keys) {
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) {
            outInput.moveAxes.y += 1.0f;
        }
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) {
            outInput.moveAxes.y -= 1.0f;
        }
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) {
            outInput.moveAxes.x += 1.0f;
        }
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) {
            outInput.moveAxes.x -= 1.0f;
        }
        if (keys[SDL_SCANCODE_Q]) {
            outInput.rotateAxis -= 1.0f;
        }
        if (keys[SDL_SCANCODE_E]) {
            outInput.rotateAxis += 1.0f;
        }
        outInput.fastPan = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) != 0;
    }
}

void MedievalApp::UpdateRtsCamera(float dt, const sim::RtsInputState& in) {
    // 1. Orbit yaw & zoom
    if (in.rotateAxis != 0.0f) {
        targetYaw_ += in.rotateAxis * 1.8f * dt;
    }
    if (in.rmbDown || in.mmbDown) {
        targetYaw_ -= in.mouseDeltaPx.x * 0.0055f;
        if (in.mmbDown) {
            pitchOffsetDeg_ = std::clamp(pitchOffsetDeg_ + in.mouseDeltaPx.y * 0.12f, -12.0f, 12.0f);
        }
    }
    targetDistance_ = std::clamp(targetDistance_ - in.wheelDelta * 2.4f, 10.0f, 52.0f);

    // 2. WASD / arrow panning relative to targetYaw_
    const glm::vec3 fwd{-std::sin(targetYaw_), 0.0f, -std::cos(targetYaw_)};
    const glm::vec3 right{std::cos(targetYaw_), 0.0f, -std::sin(targetYaw_)};
    const float panSpeed{targetDistance_ * 0.85f * (in.fastPan ? 2.0f : 1.0f)};
    targetXZ_ += glm::vec2{fwd.x * in.moveAxes.y + right.x * in.moveAxes.x,
                           fwd.z * in.moveAxes.y + right.z * in.moveAxes.x} *
                 panSpeed * dt;
    targetXZ_ = glm::clamp(targetXZ_, glm::vec2{-115.0f}, glm::vec2{115.0f});

    // 3. Exponential smoothing + pitch curve (26°..56°)
    const float alpha{1.0f - std::exp(-12.0f * dt)};
    smoothDistance_ = glm::mix(smoothDistance_, targetDistance_, alpha);
    smoothYaw_ = glm::mix(smoothYaw_, targetYaw_, alpha);
    const float tZoom{(smoothDistance_ - 10.0f) / (52.0f - 10.0f)};
    const float pitchRad{glm::radians(std::clamp(glm::mix(26.0f, 56.0f, tZoom) + pitchOffsetDeg_, 18.0f, 68.0f))};
    const glm::vec3 target3D{targetXZ_.x, SampleTerrainHeight(targetXZ_.x, targetXZ_.y), targetXZ_.y};

    camera_.SetMode(bgl::core::CameraMode::Orbit);
    camera_.SetTarget(target3D);
    camera_.SetDistance(smoothDistance_);
    camera_.SetYawPitch(smoothYaw_, pitchRad);
}

float MedievalApp::SampleTerrainHeight(float /*x*/, float /*z*/) const noexcept {
    // Replaced by sim::TerrainWorld::HeightAt in P02.
    return 0.0f;
}

void MedievalApp::OnPrepareOverlay() {
    if (uiInitialized_) {
        hudUi_.SetBackdropTextureView(pipelineManager_.GetUiBackdropView());
    }
}

void MedievalApp::OnRenderOverlay(bgl::rhi::RenderPassEncoder& swapchainPass) {
    if (uiInitialized_) {
        hudUi_.Render(swapchainPass, gpuContext_.GetWidth(), gpuContext_.GetHeight());
    }
}

void MedievalApp::Shutdown() {
    prefabs_.reset();
    if (uiInitialized_) {
        hudUi_.Shutdown();
        uiInitialized_ = false;
    }
    EngineCore::Shutdown();
}

} // namespace medieval
