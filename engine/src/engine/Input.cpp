/**
 * @file Input.cpp
 * @brief Public bgl::Input polling API implementation (keyboard, mouse, and active gamepad).
 */
#include "bgl/Input.hpp"
#include "engine/InputState.hpp"

namespace bgl::engine {

InputState& GetInputState() noexcept {
    static InputState state;
    return state;
}

} // namespace bgl::engine

namespace bgl {

bool Input::IsKeyDown(Key key) noexcept {
    return engine::GetInputState().IsKeyDown(key);
}

bool Input::IsKeyPressed(Key key) noexcept {
    return engine::GetInputState().IsKeyPressed(key);
}

bool Input::IsKeyReleased(Key key) noexcept {
    return engine::GetInputState().IsKeyReleased(key);
}

bool Input::IsMouseDown(MouseButton button) noexcept {
    return engine::GetInputState().IsMouseDown(button);
}

bool Input::IsMousePressed(MouseButton button) noexcept {
    return engine::GetInputState().IsMousePressed(button);
}

bool Input::IsMouseReleased(MouseButton button) noexcept {
    return engine::GetInputState().IsMouseReleased(button);
}

glm::vec2 Input::MousePosition() noexcept {
    return engine::GetInputState().MousePosition();
}

glm::vec2 Input::MouseDelta() noexcept {
    return engine::GetInputState().MouseDelta();
}

float Input::MouseWheel() noexcept {
    return engine::GetInputState().MouseWheel();
}

bool Input::IsGamepadConnected() noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return pad && pad->GetState().connected;
}

bool Input::IsDualSenseConnected() noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return pad && pad->GetState().connected && pad->GetState().isDualSense;
}

glm::vec2 Input::GamepadLeftStick() noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return (pad && pad->GetState().connected) ? pad->GetState().leftStick : glm::vec2{0.0f};
}

glm::vec2 Input::GamepadRightStick() noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return (pad && pad->GetState().connected) ? pad->GetState().rightStick : glm::vec2{0.0f};
}

glm::vec2 Input::GamepadCurvedLook() noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return (pad && pad->GetState().connected) ? pad->GetState().curvedLook : glm::vec2{0.0f};
}

float Input::GamepadLeftTrigger() noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return (pad && pad->GetState().connected) ? pad->GetState().leftTrigger : 0.0f;
}

float Input::GamepadRightTrigger() noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return (pad && pad->GetState().connected) ? pad->GetState().rightTrigger : 0.0f;
}

bool Input::IsGamepadButtonDown(GamepadButton button) noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return pad && pad->GetState().connected && pad->IsButtonDown(button);
}

bool Input::IsGamepadButtonPressed(GamepadButton button) noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return pad && pad->GetState().connected && pad->IsButtonPressed(button);
}

bool Input::IsGamepadButtonReleased(GamepadButton button) noexcept {
    const auto* pad{engine::GetInputState().ActiveGamepad()};
    return pad && pad->GetState().connected && pad->IsButtonReleased(button);
}

void Input::RumbleGamepad(float lowFreq, float highFreq, uint32_t durationMs) noexcept {
    if (auto* pad{engine::GetInputState().ActiveGamepad()}) {
        pad->Rumble(lowFreq, highFreq, durationMs);
    }
}

} // namespace bgl
