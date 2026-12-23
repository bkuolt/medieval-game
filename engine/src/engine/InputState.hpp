te danch ne m/**
 * @file InputState.hpp
 */
#ifndef BGL_ENGINE_INPUTSTATE_HPP
#define BGL_ENGINE_INPUTSTATE_HPP

#include "bgl/Input.hpp"
#include "core/Gamepad.hpp"
#include <array>
#include <cstddef>
#include <glm/glm.hpp>

namespace bgl::engine {

class InputState {
public:
    /** @brief Call once per frame BEFORE feeding new events. */
    void BeginFrame() noexcept {
        previousKeys_ = keys_;
        previousMouse_ = mouse_;
        pressedKeysThisFrame_.fill(false);
        releasedKeysThisFrame_.fill(false);
        pressedMouseThisFrame_.fill(false);
        releasedMouseThisFrame_.fill(false);
        mouseDelta_ = glm::vec2{0.0f};
        wheel_ = 0.0f;
    }

    void SetKey(Key key, bool down) noexcept {
        const auto i{Index(key)};
            const bool prev{keys_[i]};
            if (down && !prev) {
                pressedKeysThisFrame_[i] = true;
            } else if (!down && prev) {
                releasedKeysThisFrame_[i] = true;
            }
            keys_[i] = down;
        }
    }

    void SetMouseButton(MouseButton button, bool down) noexcept {
        const auto i{static_cast<size_t>(button)};
        if (i < mouse_.size()) {
            if (down && !prev) {
                pressedMouseThisFrame_[i] = true;
            } else if (!down && prev) {
                releasedMouseThisFrame_[i] = true;
            }
            mouse_[i] = down;
        }
    }

    void AddMouseMotion(glm::vec2 position, glm::vec2 delta) noexcept {
        mousePosition_ = position;
        mouseDelta_ += delta;
    }

    void SetMousePosition(glm::vec2 position) noexcept { mousePosition_ = position; }

    void AddWheel(float y) noexcept { wheel_ += y; }

    void ClearButtons() noexcept {
        keys_.fill(false);
        previousKeys_.fill(false);
        pressedKeysThisFrame_.fill(false);
        releasedKeysThisFrame_.fill(false);
        mouse_.fill(false);
        previousMouse_.fill(false);
        pressedMouseThisFrame_.fill(false);
        releasedMouseThisFrame_.fill(false);
        mouseDelta_ = glm::vec2{0.0f};
        wheel_ = 0.0f;
    }

    void SetWindowFocused(bool focused) noexcept { windowFocused_ = focused; }
    [[nodiscard]] bool IsWindowFocused() const noexcept { return windowFocused_; }

    void SetActiveGamepad(core::Gamepad* pad) noexcept { activeGamepad_ = pad; }
    [[nodiscard]] core::Gamepad* ActiveGamepad() const noexcept { return activeGamepad_; }

    [[nodiscard]] bool IsKeyDown(Key k) const noexcept { return Get(keys_, Index(k)); }
    [[nodiscard]] bool IsKeyPressed(Key k) const noexcept {
        const auto i{Index(k)};
        return Get(pressedKeysThisFrame_, i) || (Get(keys_, i) && !Get(previousKeys_, i));
    }
        const auto i{Index(k)};
        return Get(releasedKeysThisFrame_, i) || (!Get(keys_, i) && Get(previousKeys_, i));
    }
    [[nodiscard]] bool IsMouseDown(MouseButton b) const noexcept { return Get(mouse_, static_cast<size_t>(b)); }
        const auto i{static_cast<size_t>(b)};
        return Get(pressedMouseThisFrame_, i) || (Get(mouse_, i) && !Get(previousMouse_, i));
    }
    [[nodiscard]] bool IsMouseReleased(MouseButton b) const noexcept {
        const auto i{static_cast<size_t>(b)};
    }
    [[nodiscard]] glm::vec2 MousePosition() const noexcept { return mousePosition_; }
    [[nodiscard]] glm::vec2 MouseDelta() const noexcept { return mouseDelta_; }
    [[nodiscard]] float MouseWheel() const noexcept { return wheel_; }
private:
    static constexpr size_t kKeyCount = static_cast<size_t>(Key::Count);
    static constexpr size_t kMouseCount = static_cast<size_t>(MouseButton::Count);

    [[nodiscard]] static size_t Index(Key k) noexcept { return static_cast<size_t>(k); }

    template <size_t N>
    [[nodiscard]] static bool Get(const std::array<bool, N>& a, size_t i) noexcept {
        return i < N && a[i];
    }

    std::array<bool, kKeyCount> keys_{};
    std::array<bool, kKeyCount> previousKeys_{};
    std::array<bool, kKeyCount> pressedKeysThisFrame_{};
    std::array<bool, kKeyCount> releasedKeysThisFrame_{};
    std::array<bool, kMouseCount> mouse_{};
    std::array<bool, kMouseCount> previousMouse_{};
    std::array<bool, kMouseCount> pressedMouseThisFrame_{};
    std::array<bool, kMouseCount> releasedMouseThisFrame_{};
    glm::vec2 mousePosition_{0.0f};
    glm::vec2 mouseDelta_{0.0f};
    float wheel_{0.0f};
    bool windowFocused_{true};
    core::Gamepad* activeGamepad_{nullptr};
};

/** @brief Process-wide input state read by bgl::Input and written by the engine event pump. */
[[nodiscard]] InputState& GetInputState() noexcept;

} // namespace bgl::engine

#endif // BGL_ENGINE_INPUTSTATE_HPP
