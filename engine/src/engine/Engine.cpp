/**
 * @file Engine.cpp
 * @brief Public bgl::Engine facade implementation delegating to Engine::Impl.
 */
#include "bgl/Engine.hpp"
#include "core/Log.hpp"
#include "core/NetworkFetcher.hpp"
#include "engine/EngineImpl.hpp"
#include "engine/GuiInternal.hpp"
#include "scene/TextureDecoder.hpp"
#include <utility>

namespace bgl {

Engine::Engine() : impl_(std::make_unique<Impl>()) {}

Engine::~Engine() {
    if (impl_) {
        impl_->Shutdown();
    }
}

Result<std::unique_ptr<Engine>> Engine::Create(const EngineConfig& config) {
    auto engine{std::unique_ptr<Engine>(new Engine())};
    engine->impl_->config_ = config;
    engine->impl_->settings_ = config.render;

    engine::EngineCoreConfig coreCfg{};
    coreCfg.width = config.width;
    coreCfg.height = config.height;
    coreCfg.windowTitle = config.title;
    coreCfg.backend = config.backend;
    coreCfg.headless = config.headless;

    if (auto res{engine->impl_->Initialize(coreCfg)}; !res) {
        return std::unexpected(res.error());
    }

    auto& ctx{engine->impl_->GetContext()};
    if (auto guiRes{engine->impl_->gui_.Initialize(ctx.GetDevicePtr(), ctx.GetPreferredFormat(), 1)}; !guiRes) {
        BGL_LOG_WARN("Could not initialize UiContext: {}", guiRes.error());
    }

    engine->impl_->ApplySettings();
    engine->impl_->guiAnchor_ = std::make_shared<gui::detail::GuiAnchor>(gui::detail::GuiAnchor{&engine->impl_->gui_});
    engine::g_registeredGuiAnchor = engine->impl_->guiAnchor_;
    return engine;
}

bool Engine::PollEvents() {
    return impl_->PollEvents();
}

void Engine::Update(float deltaTime) {
    impl_->Update(deltaTime);
}

void Engine::Render() {
    impl_->RenderFrame();
}

bool Engine::IsRunning() const noexcept {
    return impl_->IsRunning();
}

void Engine::Quit() noexcept {
    impl_->RequestClose();
}

Result<void> Engine::LoadModel(std::string_view pathOrUrl) {
    return impl_->LoadSceneFromUri(pathOrUrl);
}

Result<void> Engine::LoadModel(std::span<const uint8_t> data, std::string_view name) {
    return impl_->LoadScene(data, name);
}

Camera& Engine::GetCamera() noexcept {
    return impl_->GetCamera();
}

const Camera& Engine::GetCamera() const noexcept {
    return impl_->GetCamera();
}

void Engine::FrameAll() noexcept {
    impl_->FrameAll();
}

RenderSettings& Engine::Settings() noexcept {
    return impl_->settings_;
}

const RenderSettings& Engine::Settings() const noexcept {
    return impl_->settings_;
}

uint32_t Engine::Width() const noexcept {
    return impl_->GetContext().GetWidth();
}

uint32_t Engine::Height() const noexcept {
    return impl_->GetContext().GetHeight();
}

BackendType Engine::GetBackend() const noexcept {
    return impl_->GetContext().GetBackendType();
}

void Engine::SetResizeCallback(std::function<void(uint32_t width, uint32_t height)> callback) {
    impl_->resizeCb_ = std::move(callback);
}

void Engine::SetFileDropCallback(std::function<void(std::string_view path)> callback) {
    impl_->dropCb_ = std::move(callback);
}

Result<std::shared_ptr<SpriteTexture>> Engine::LoadSpriteTexture(std::string_view pathOrUrl, bool nearestFilter) {
    return impl_->LoadSpriteTexture(pathOrUrl, nearestFilter);
}

Result<std::shared_ptr<SpriteTexture>> Engine::LoadSpriteTexture(std::span<const uint8_t> data,
                                                                 std::string_view formatHint, bool nearestFilter) {
    return impl_->LoadSpriteTexture(data, formatHint, nearestFilter);
}

void Engine::DrawSprite(const Sprite& sprite) {
    impl_->SubmitSprite(sprite);
}

void Engine::DrawBillboard(const Billboard& billboard) {
    impl_->SubmitBillboard(billboard);
}

Result<void> Engine::SaveScreenshot(std::string_view outputPath) {
    return impl_->SaveScreenshot(outputPath);
}

void Engine::SetTimeOfDay(float hours) noexcept {
    impl_->SetTimeOfDay(hours);
}

float Engine::GetTimeOfDay() const noexcept {
    return impl_->GetTimeOfDay();
}

void Engine::SetFixedTimestepHz(float hz) noexcept {
    impl_->SetFixedTimestepHz(hz);
}

bool Engine::IsHeadless() const noexcept {
    return impl_->config_.headless;
}

} // namespace bgl
