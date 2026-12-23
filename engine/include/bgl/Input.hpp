/**
 * @file Input.hpp
 * @brief Polling-based keyboard, mouse, and gamepad input. Query state once per frame in App::OnUpdate().
 */
#ifndef BGL_PUBLIC_INPUT_HPP
#define BGL_PUBLIC_INPUT_HPP

#include "core/InputTypes.hpp"
#include <cstdint>
#include <glm/glm.hpp>

namespace bgl {

/** @brief Physical keyboard key codes supported by `bgl::Input`. */
using Key = core::Key;

/** @brief Physical mouse buttons recognized by `bgl::Input`. */
using MouseButton = core::MouseButton;

/** @brief Standard digital gamepad buttons mapped across SDL2 controllers and DualSense. */
using GamepadButton = core::GamepadButton;

/** @brief Static polling API updated every frame by `Engine::PollEvents()` / `EngineCore::PumpPlatformEvents()`. */
class Input {
public:
    /** @brief Checks whether a key is currently held down. */
    [[nodiscard]] static bool IsKeyDown(Key key) noexcept;
    /** @brief Checks whether a key transitioned from up to down during the current frame. */
    [[nodiscard]] static bool IsKeyPressed(Key key) noexcept;
    /** @brief Checks whether a key transitioned from down to up during the current frame. */
    [[nodiscard]] static bool IsKeyReleased(Key key) noexcept;

    /** @brief Checks whether a mouse button is currently held down. */
    [[nodiscard]] static bool IsMouseDown(MouseButton button) noexcept;
    /** @brief Checks whether a mouse button was pressed during the current frame. */
    [[nodiscard]] static bool IsMousePressed(MouseButton button) noexcept;
    /** @brief Checks whether a mouse button was released during the current frame. */
    [[nodiscard]] static bool IsMouseReleased(MouseButton button) noexcept;

    /** @brief Returns cursor coordinates in window pixels (origin at top-left corner). */
    [[nodiscard]] static glm::vec2 MousePosition() noexcept;
    /** @brief Returns cumulative cursor movement during the current frame in pixels. */
    [[nodiscard]] static glm::vec2 MouseDelta() noexcept;
    /** @brief Returns vertical scroll wheel delta for the current frame. */
    [[nodiscard]] static float MouseWheel() noexcept;

    /** @brief Returns `true` if a controller is connected to the active EngineCore gamepad slot. */
    [[nodiscard]] static bool IsGamepadConnected() noexcept;
    /** @brief Returns `true` if the connected controller is a PS5 DualSense / DualSense Edge. */
    [[nodiscard]] static bool IsDualSenseConnected() noexcept;
    /** @brief Returns deadzoned left analog stick axes (`[-1, 1]`). */
    [[nodiscard]] static glm::vec2 GamepadLeftStick() noexcept;
    /** @brief Returns deadzoned right analog stick axes (`[-1, 1]`). */
    [[nodiscard]] static glm::vec2 GamepadRightStick() noexcept;
    /** @brief Returns curved PS5-style look/orbit vector computed from the right stick. */
    [[nodiscard]] static glm::vec2 GamepadCurvedLook() noexcept;
    /** @brief Returns left analog trigger value in `[0, 1]`. */
    [[nodiscard]] static float GamepadLeftTrigger() noexcept;
    /** @brief Returns right analog trigger value in `[0, 1]`. */
    [[nodiscard]] static float GamepadRightTrigger() noexcept;
    /** @brief Checks whether a gamepad button is currently held down. */
    [[nodiscard]] static bool IsGamepadButtonDown(GamepadButton button) noexcept;
    /** @brief Checks whether a gamepad button was pressed during the current frame. */
    [[nodiscard]] static bool IsGamepadButtonPressed(GamepadButton button) noexcept;
    /** @brief Checks whether a gamepad button was released during the current frame. */
    [[nodiscard]] static bool IsGamepadButtonReleased(GamepadButton button) noexcept;
    /** @brief Triggers a haptic rumble pulse on the active controller. */
    static void RumbleGamepad(float lowFreq, float highFreq, uint32_t durationMs = 80) noexcept;
};

} // namespace bgl

#endif // BGL_PUBLIC_INPUT_HPP
