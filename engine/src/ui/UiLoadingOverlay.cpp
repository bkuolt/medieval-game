/**
 * @file UiLoadingOverlay.cpp
 * @brief Implementation of the reusable `UiLoadingOverlay` widget controller.
 */
#include "ui/UiLoadingOverlay.hpp"
#include <algorithm>

namespace bgl::ui {

void UiLoadingOverlay::Initialize(UiContext& ui, float width) {
    Reset();
    panel_ = ui.CreatePanel({
        .title = "Loading...",
        .x = 0.0f,
        .y = 0.0f,
        .width = width,
        .anchor = Anchor::Center,
        .frosted = true,
        .accentBar = true,
        .visible = false,
    });
    statusLabel_ = panel_.AddLabel("Preparing assets...");
    progressBar_ = panel_.AddProgress({.fraction = 0.0f, .statusText = "0%"});
}

void UiLoadingOverlay::Show(std::string_view title, std::string_view status, float progress01) {
    if (!panel_.IsValid()) {
        return;
    }
    panel_.SetText(title);
    panel_.SetVisible(true);
    visible_ = true;
    fadingOut_ = false;
    alpha_ = 1.0f;
    Update(progress01, status);
}

void UiLoadingOverlay::Update(float progress01, std::string_view status) {
    if (!panel_.IsValid()) {
        return;
    }
    const float clamped{std::clamp(progress01, 0.0f, 1.0f)};
    if (!status.empty() && statusLabel_.IsValid()) {
        statusLabel_.SetText(status);
    }
    if (progressBar_.IsValid()) {
        progressBar_.SetProgress(clamped, status);
    }
}

void UiLoadingOverlay::Hide(bool immediate) {
    if (!panel_.IsValid()) {
        visible_ = false;
        fadingOut_ = false;
        alpha_ = 0.0f;
        return;
    }
    if (immediate) {
        visible_ = false;
        fadingOut_ = false;
        alpha_ = 0.0f;
        panel_.SetVisible(false);
    } else if (visible_) {
        fadingOut_ = true;
    }
}

void UiLoadingOverlay::Tick(float dt) {
    if (!panel_.IsValid() || !visible_ || !fadingOut_) {
        return;
    }
    alpha_ = std::max(0.0f, alpha_ - std::max(0.0f, dt) * 3.0f);
    panel_.SetStyle({.opacity = alpha_});
    if (alpha_ <= 0.001f) {
        visible_ = false;
        fadingOut_ = false;
        panel_.SetVisible(false);
        panel_.SetStyle({.opacity = 1.0f});
    }
}

void UiLoadingOverlay::Reset() noexcept {
    if (panel_.IsValid()) {
        panel_.Remove();
    }
    panel_ = {};
    statusLabel_ = {};
    progressBar_ = {};
    visible_ = false;
    fadingOut_ = false;
    alpha_ = 0.0f;
}

} // namespace bgl::ui
