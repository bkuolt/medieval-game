/**
 * @file EngineImpl.hpp
 * @brief Internal Pimpl implementation of bgl::Engine backed by engine::EngineCore.
 */
#ifndef BGL_ENGINE_ENGINEIMPL_HPP
#define BGL_ENGINE_ENGINEIMPL_HPP

#include "bgl/Engine.hpp"
#include "engine/EngineCore.hpp"
#include "engine/GuiInternal.hpp"
#include "ui/UiContext.hpp"
#include <array>
#include <functional>
#include <memory>

struct SDL_Cursor;

namespace bgl {

/**
 * @brief Internal Pimpl state for @ref bgl::Engine, inheriting windowing/RHI/render loop from @ref engine::EngineCore.
 */
struct Engine::Impl final : engine::EngineCore {
    friend class Engine;
    EngineConfig config_{};                               ///< Startup configuration supplied by @ref App::Configure.
    RenderSettings settings_{};                           ///< User-facing mutable render settings.
    RenderSettings applied_{};                            ///< Last settings snapshot pushed to GPU subsystems.
    bool settingsApplied_{false};                         ///< Tracks whether @ref applied_ has been initialized.
    ui::UiContext gui_{};                                 ///< Retained analytical SDF UI context.
    std::shared_ptr<gui::detail::GuiAnchor> guiAnchor_{}; ///< Shared anchor for @ref bgl::gui facade calls.
    ui::UiInputState guiInput_{};                         ///< Per-frame pointer/keyboard state fed into @ref gui_.
    std::function<void(uint32_t, uint32_t)> resizeCb_{};  ///< Optional user resize callback.
    std::function<void(std::string_view)> dropCb_{};      ///< Optional user file-drop callback.
    bool guiWantsMouse_{false};                           ///< `true` when the retained UI consumes pointer input.
    bool clipboardWired_{false};                          ///< Tracks SDL clipboard callback registration.
    ui::UiCursor lastCursor_{ui::UiCursor::Arrow};        ///< Cached cursor shape to avoid redundant OS calls.
    std::array<SDL_Cursor*, 4> systemCursors_{};          ///< Owned SDL system cursor handles.

    /** @brief Diffs @ref settings_ against @ref applied_ and propagates changes to renderer subsystems. */
    void ApplySettings();
    /** @brief Pumps SDL2 events, updates input/GUI state, and returns `false` on quit. */
    bool PollEvents();
    /** @brief Advances animation, default camera controls, and GUI simulation for one frame. */
    void Update(float deltaTime);
    /** @brief Executes one full render frame (shadow, opaque, transparent, post-process, UI). */
    void RenderFrame();
    /** @brief Releases cursors, UI resources, and underlying @ref EngineCore state. */
    void Shutdown() override;

protected:
    /** @brief Prepares retained UI layout and vertex buffers prior to the swapchain pass. */
    void OnPrepareOverlay() override;
    /** @brief Records retained UI draw commands into `swapchainPass`. */
    void OnRenderOverlay(rhi::RenderPassEncoder& swapchainPass) override;
    /** @brief Forwards HiDPI drawable resize notifications to user callbacks. */
    void OnResize(uint32_t width, uint32_t height) override;
    /** @brief Dispatches dropped URIs to user callbacks and optional auto-load. */
    void OnFileDropUri(std::string_view sanitizedUri) override;
};

} // namespace bgl

#endif // BGL_ENGINE_ENGINEIMPL_HPP
