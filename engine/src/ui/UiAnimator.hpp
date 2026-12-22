/**
 * @file UiAnimator.hpp
 * @brief Retained UI tweening and spring-damper animation controller.
 */
#ifndef BGL_UI_UIANIMATOR_HPP
#define BGL_UI_UIANIMATOR_HPP

#include "ui/UiTypes.hpp"
#include <functional>
#include <vector>

namespace bgl::ui {

class UiContext;

/**
 * @enum EaseType
 * @brief Standard easing curves for retained UI property tweens.
 */
enum class EaseType : uint8_t {
    Linear = 0,
    EaseInQuad = 1,
    EaseOutQuad = 2,
    EaseInOutQuad = 3,
    EaseOutCubic = 4,
    EaseInOutCubic = 5,
    EaseOutBack = 6,
    EaseOutElastic = 7,
};

/**
 * @enum AnimProp
 * @brief Animatable scalar properties on retained `UiNode` instances.
 */
enum class AnimProp : uint8_t {
    TranslateX = 0,
    TranslateY = 1,
    ScaleX = 2,
    ScaleY = 3,
    RotationRad = 4,
    HoverMix = 5,
};

/**
 * @struct UiTween
 * @brief Active finite-duration eased property interpolation.
 */
struct UiTween {
    UiId target{};
    AnimProp prop{AnimProp::TranslateX};
    float from{0.0f};
    float to{0.0f};
    float durationSec{0.25f};
    float elapsedSec{0.0f};
    EaseType ease{EaseType::EaseOutCubic};
    std::function<void()> onComplete{};
};

/**
 * @struct UiSpring
 * @brief Active damped harmonic spring driving a widget property toward a target value.
 */
struct UiSpring {
    UiId target{};
    AnimProp prop{AnimProp::ScaleX};
    float value{0.0f};
    float targetValue{0.0f};
    float velocity{0.0f};
    float stiffness{180.0f};
    float damping{18.0f};
    float settleThreshold{0.001f};
};

/**
 * @class UiAnimator
 * @brief Manages per-node tweens and spring simulations ticked once per UI frame.
 */
class UiAnimator {
public:
    /** @brief Evaluates an easing curve at normalized time `t` clamped to `[0, 1]`. */
    [[nodiscard]] static float EvaluateEase(EaseType ease, float t) noexcept;

    /** @brief Reads the current value of `prop` from `node`. */
    [[nodiscard]] static float ReadProp(const UiNode& node, AnimProp prop) noexcept;

    /** @brief Writes `value` into `prop` on `node`. */
    static void WriteProp(UiNode& node, AnimProp prop, float value) noexcept;

    /** @brief Starts or replaces a tween on `(target, prop)`. */
    void AddTween(const UiContext& ctx, UiTween tween);

    /** @brief Starts or retargets a spring simulation on `(target, prop)` preserving velocity. */
    void AddSpring(const UiContext& ctx, const UiSpring& spring);

    /** @brief Cancels all tweens and springs associated with `target`. */
    void CancelForNode(UiId target) noexcept;

    /** @brief Clears all active tweens and springs. */
    void Clear() noexcept;

    /** @brief Advances all tweens and springs; returns true if any node property mutated. */
    bool Tick(UiContext& ctx, float deltaTime);

    [[nodiscard]] size_t ActiveCount() const noexcept { return tweens_.size() + springs_.size(); }

private:
    std::vector<UiTween> tweens_{};
    std::vector<UiSpring> springs_{};
};

} // namespace bgl::ui

#endif // BGL_UI_UIANIMATOR_HPP
