/**
 * @file MedievalApp.hpp
 * @brief Native SDL2 application shell for the medieval settlement game built on bgl::engine::EngineCore.
 */
#ifndef MEDIEVAL_GAME_MEDIEVALAPP_HPP
#define MEDIEVAL_GAME_MEDIEVALAPP_HPP

#include "engine/EngineCore.hpp"
#include "render/PrefabRegistry.hpp"
#include "sim/GameTypes.hpp"
#include "ui/UiContext.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>

namespace medieval {

/**
 * @struct MedievalAppConfig
 * @brief Command-line startup parameters for the medieval game executable.
 */
struct MedievalAppConfig {
    uint32_t width{1280};
    uint32_t height{720};
    bgl::core::BackendType backend{bgl::core::BackendType::Auto};
    bool headless{false};
    bool enableValidation{false};
    uint64_t maxFrames{0}; ///< 0 = run until window closed or ESC pressed.
};

/**
 * @class MedievalApp
 * @brief Owns the SDL2 event loop, RTS orbit camera, PrefabRegistry, and retained SDF UI context.
 */
class MedievalApp final : public bgl::engine::EngineCore {
public:
    MedievalApp();
    ~MedievalApp() override;

    bgl::core::Result<void> Initialize(const MedievalAppConfig& config);
    int Run();
    void Shutdown() override;

protected:
    void OnPrepareOverlay() override;
    void OnRenderOverlay(bgl::rhi::RenderPassEncoder& swapchainPass) override;

private:
    void PollInput(float dt, sim::RtsInputState& outInput);
    void UpdateRtsCamera(float dt, const sim::RtsInputState& in);
    void SetupPrototypeScene();
    [[nodiscard]] float SampleTerrainHeight(float x, float z) const noexcept;

    MedievalAppConfig appConfig_{};
    bgl::ui::UiContext hudUi_{};
    bgl::ui::UiInputState uiInput_{};
    bool uiInitialized_{false};
    std::unique_ptr<render::PrefabRegistry> prefabs_{};

    // RTS camera state (smoothed with unscaled dt).
    glm::vec2 targetXZ_{0.0f, 0.0f};
    float targetYaw_{glm::radians(38.0f)};
    float smoothYaw_{glm::radians(38.0f)};
    float targetDistance_{20.0f};
    float smoothDistance_{20.0f};
    float pitchOffsetDeg_{0.0f};

    bool lmbDownPrev_{false};
    bool lmbDragged_{false};
    glm::vec2 lmbDownPosPx_{0.0f, 0.0f};
    uint64_t frameCount_{0};
};

} // namespace medieval

#endif // MEDIEVAL_GAME_MEDIEVALAPP_HPP
