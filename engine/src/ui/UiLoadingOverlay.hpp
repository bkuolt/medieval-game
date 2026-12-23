/**
 * @file UiLoadingOverlay.hpp
 * @brief Reusable loading overlay widget controller wrapping panel, title, status label, progress bar, and fade-out.
 */
#ifndef BGL_UI_UILOADINGOVERLAY_HPP
#define BGL_UI_UILOADINGOVERLAY_HPP

#include "ui/UiContext.hpp"
#include <string_view>

namespace bgl::ui {

/**
 * @class UiLoadingOverlay
 * @brief Lightweight reusable loading card with smooth alpha fade-out on top of `UiContext`.
 */
class UiLoadingOverlay {
public:
    void Initialize(UiContext& ui, float width = 460.0f);
    void Show(std::string_view title, std::string_view status = {}, float progress01 = 0.0f);
    void Update(float progress01, std::string_view status = {});
    void Hide(bool immediate = false);
    void Tick(float dt);
    void Reset() noexcept;

    [[nodiscard]] bool IsVisible() const noexcept { return visible_; }
    [[nodiscard]] float Alpha() const noexcept { return alpha_; }
    [[nodiscard]] UiWidget Panel() const noexcept { return panel_; }

private:
    UiWidget panel_{};
    UiWidget statusLabel_{};
    UiWidget progressBar_{};
    bool visible_{false};
    bool fadingOut_{false};
    float alpha_{0.0f};
};

} // namespace bgl::ui

#endif // BGL_UI_UILOADINGOVERLAY_HPP
