/**
 * @file UiAnimator.cpp
 * @brief Easing evaluation, tween stepping, and semi-implicit Euler spring integration for retained UI nodes.
 */
#include "ui/UiAnimator.hpp"
#include "ui/UiContext.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace bgl::ui {

float UiAnimator::EvaluateEase(EaseType ease, float t) noexcept {
    const float u{std::clamp(t, 0.0f, 1.0f)};
    switch (ease) {
    case EaseType::Linear:
        return u;
    case EaseType::EaseInQuad:
        return u * u;
    case EaseType::EaseOutQuad:
        return 1.0f - (1.0f - u) * (1.0f - u);
    case EaseType::EaseInOutQuad:
        return (u < 0.5f) ? (2.0f * u * u) : (1.0f - std::pow(-2.0f * u + 2.0f, 2.0f) * 0.5f);
    case EaseType::EaseOutCubic:
        return 1.0f - std::pow(1.0f - u, 3.0f);
    case EaseType::EaseInOutCubic:
        return (u < 0.5f) ? (4.0f * u * u * u) : (1.0f - std::pow(-2.0f * u + 2.0f, 3.0f) * 0.5f);
    case EaseType::EaseOutBack: {
        constexpr float c1{1.70158f};
        constexpr float c3{c1 + 1.0f};
        const float m{u - 1.0f};
        return 1.0f + c3 * m * m * m + c1 * m * m;
    }
    case EaseType::EaseOutElastic: {
        if (u <= 0.0f) {
            return 0.0f;
        }
        if (u >= 1.0f) {
            return 1.0f;
        }
        constexpr float c4{(2.0f * std::numbers::pi_v<float>) / 3.0f};
        return std::pow(2.0f, -10.0f * u) * std::sin((u * 10.0f - 0.75f) * c4) + 1.0f;
    }
    default:
        return u;
    }
}

float UiAnimator::ReadProp(const UiNode& node, AnimProp prop) noexcept {
    switch (prop) {
    case AnimProp::TranslateX:
        return node.transform.translate.x;
    case AnimProp::TranslateY:
        return node.transform.translate.y;
    case AnimProp::ScaleX:
        return node.transform.scale.x;
    case AnimProp::ScaleY:
        return node.transform.scale.y;
    case AnimProp::RotationRad:
        return node.transform.rotationRad;
    case AnimProp::HoverMix:
        return node.hoverMix;
    default:
        return 0.0f;
    }
}

void UiAnimator::WriteProp(UiNode& node, AnimProp prop, float value) noexcept {
    switch (prop) {
    case AnimProp::TranslateX:
        node.transform.translate.x = value;
        break;
    case AnimProp::TranslateY:
        node.transform.translate.y = value;
        break;
    case AnimProp::ScaleX:
        node.transform.scale.x = value;
        break;
    case AnimProp::ScaleY:
        node.transform.scale.y = value;
        break;
    case AnimProp::RotationRad:
        node.transform.rotationRad = value;
        break;
    case AnimProp::HoverMix:
        node.hoverMix = std::clamp(value, 0.0f, 1.0f);
        break;
    default:
        break;
    }
}

void UiAnimator::AddTween(const UiContext& ctx, UiTween tween) {
    const UiNode* node{ctx.GetNode(tween.target)};
    if (!node) {
        return;
    }
    if (std::isnan(tween.from)) {
        tween.from = ReadProp(*node, tween.prop);
    }
    tween.durationSec = std::max(1e-4f, tween.durationSec);
    tween.elapsedSec = 0.0f;

    std::erase_if(springs_, [&](const UiSpring& s) { return s.target == tween.target && s.prop == tween.prop; });
    for (auto& existing : tweens_) {
        if (existing.target == tween.target && existing.prop == tween.prop) {
            existing = std::move(tween);
            return;
        }
    }
    tweens_.push_back(std::move(tween));
}

void UiAnimator::AddSpring(const UiContext& ctx, const UiSpring& spring) {
    const UiNode* node{ctx.GetNode(spring.target)};
    if (!node) {
        return;
    }
    std::erase_if(tweens_, [&](const UiTween& t) { return t.target == spring.target && t.prop == spring.prop; });
    for (auto& existing : springs_) {
        if (existing.target == spring.target && existing.prop == spring.prop) {
            existing.targetValue = spring.targetValue;
            existing.stiffness = spring.stiffness;
            existing.damping = spring.damping;
            existing.settleThreshold = spring.settleThreshold;
            return;
        }
    }
    UiSpring copy{spring};
    copy.value = ReadProp(*node, spring.prop);
    springs_.push_back(copy);
}

void UiAnimator::CancelForNode(UiId target) noexcept {
    std::erase_if(tweens_, [&](const UiTween& t) { return t.target == target; });
    std::erase_if(springs_, [&](const UiSpring& s) { return s.target == target; });
}

void UiAnimator::Clear() noexcept {
    tweens_.clear();
    springs_.clear();
}

bool UiAnimator::Tick(UiContext& ctx, float deltaTime) {
    if (deltaTime <= 0.0f || (tweens_.empty() && springs_.empty())) {
        return false;
    }

    bool mutated{false};
    std::vector<std::function<void()>> completedCallbacks;

    for (size_t i{0}; i < tweens_.size();) {
        UiTween& tw{tweens_[i]};
        UiNode* node{ctx.GetNode(tw.target)};
        if (!node) {
            tweens_.erase(tweens_.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        tw.elapsedSec += deltaTime;
        const float normT{std::clamp(tw.elapsedSec / tw.durationSec, 0.0f, 1.0f)};
        const float eased{EvaluateEase(tw.ease, normT)};
        const float val{tw.from + (tw.to - tw.from) * eased};
        WriteProp(*node, tw.prop, val);
        mutated = true;

        if (normT >= 1.0f) {
            WriteProp(*node, tw.prop, tw.to);
            if (tw.onComplete) {
                completedCallbacks.push_back(std::move(tw.onComplete));
            }
            tweens_.erase(tweens_.begin() + static_cast<ptrdiff_t>(i));
        } else {
            ++i;
        }
    }

    const float subDt{std::min(deltaTime, 0.05f)};
    for (size_t i{0}; i < springs_.size();) {
        UiSpring& sp{springs_[i]};
        UiNode* node{ctx.GetNode(sp.target)};
        if (!node) {
            springs_.erase(springs_.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        const float disp{sp.value - sp.targetValue};
        const float force{-sp.stiffness * disp - sp.damping * sp.velocity};
        sp.velocity += force * subDt;
        sp.value += sp.velocity * subDt;
        mutated = true;

        if (std::abs(sp.targetValue - sp.value) <= sp.settleThreshold && std::abs(sp.velocity) <= sp.settleThreshold) {
            sp.value = sp.targetValue;
            WriteProp(*node, sp.prop, sp.targetValue);
            springs_.erase(springs_.begin() + static_cast<ptrdiff_t>(i));
        } else {
            WriteProp(*node, sp.prop, sp.value);
            ++i;
        }
    }

    for (auto& cb : completedCallbacks) {
        if (cb) {
            cb();
        }
    }
    return mutated;
}

} // namespace bgl::ui
