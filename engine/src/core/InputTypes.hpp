/**
 * @file InputTypes.hpp
 * @brief Backend-free keyboard, mouse, and gamepad identifier enums shared across core, engine, and public SDK.
 */
#ifndef BGL_CORE_INPUTTYPES_HPP
#define BGL_CORE_INPUTTYPES_HPP

#include <cstdint>

namespace bgl::core {

/** @brief Physical keyboard key codes supported by `bgl::Input` and `InputActionMap`. */
enum class Key : uint16_t {
    Unknown = 0,
    A,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    S,
    T,
    U,
    V,
    W,
    X,
    Y,
    Z,
    Num0,
    Num1,
    Num2,
    Num3,
    Num4,
    Num5,
    Num6,
    Num7,
    Num8,
    Num9,
    Space,
    Enter,
    Escape,
    Tab,
    Backspace,
    LeftShift,
    LeftCtrl,
    LeftAlt,
    Up,
    Down,
    Left,
    Right,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    RightShift,
    RightCtrl,
    RightAlt,
    Comma,
    Period,
    Slash,
    Minus,
    Equal,
    Grave,
    KpEnter,
    LeftBracket,
    RightBracket,
    Semicolon,
    Apostrophe,
    KpPlus,
    KpMinus,
    Count ///< Total enumerator sentinel (not a valid key).
};

/** @brief Physical mouse buttons recognized by `bgl::Input`. */
enum class MouseButton : uint8_t { Left = 0, Middle = 1, Right = 2, Count };

/** @brief Standard digital gamepad buttons mapped across SDL2 controllers and DualSense. */
enum class GamepadButton : uint8_t {
    South = 0,
    East,
    West,
    North,
    LeftShoulder,
    RightShoulder,
    Start,
    Back,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    LeftStick,
    RightStick,
    Count
};

} // namespace bgl::core

#endif // BGL_CORE_INPUTTYPES_HPP
