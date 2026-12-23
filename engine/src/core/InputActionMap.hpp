/**
 * @file InputActionMap.hpp
 * @brief Lightweight backend-free action & axis mapping with digital ramping, deadzone/expo curves, and buffering.
 */
#ifndef BGL_CORE_INPUTACTIONMAP_HPP
#define BGL_CORE_INPUTACTIONMAP_HPP

#include "core/Gamepad.hpp"
#include "core/InputTypes.hpp"
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bgl::core {

/** @brief Converts a key name (e.g. `"W"`, `"LeftBracket"`, `"Space"`) to a `core::Key`. */
[[nodiscard]] std::optional<Key> KeyFromName(std::string_view name) noexcept;

/** @brief Converts a `core::Key` into its canonical string identifier. */
[[nodiscard]] std::string_view NameFromKey(Key key) noexcept;

/** @brief Gamepad analog source mapped onto a virtual 1D axis. */
enum class GamepadAxisSource : uint8_t {
    None = 0,
    LeftX,
    LeftY,
    RightX,
    RightY,
    LeftTrigger,
    RightTrigger,
    TriggerDiff, ///< rightTrigger - leftTrigger
};

/**
 * @class InputActionMap
 * @brief Reusable key/gamepad binding registry with optional digital axis ramping and press buffering.
 */
class InputActionMap {
public:
    struct ActionBinding {
        std::vector<Key> keys{};
        std::vector<GamepadButton> gamepadButtons{};
        bool held{false};
        bool pressed{false};
        float bufferTimerSec{0.0f};
    };

    struct AxisBinding {
        std::vector<Key> negKeys{};
        std::vector<Key> posKeys{};
        GamepadAxisSource padSource{GamepadAxisSource::None};
        float deadzone{0.12f};
        float expo{1.0f};
        float rampUpPerSec{0.0f};   ///< 0 = instant response
        float rampDownPerSec{0.0f}; ///< 0 = instant return to zero
        float kbValue{0.0f};
        float value{0.0f};
    };

    void BindAction(std::string name, std::vector<Key> keys, std::vector<GamepadButton> gamepadButtons = {});
    void BindAxis(std::string name, std::vector<Key> negKeys, std::vector<Key> posKeys,
                  GamepadAxisSource padSource = GamepadAxisSource::None, float deadzone = 0.12f, float expo = 1.0f,
                  float rampUpPerSec = 0.0f, float rampDownPerSec = 0.0f);

    void Update(float dt, const std::function<bool(Key)>& isKeyDown, const std::function<bool(Key)>& isKeyPressed,
                const Gamepad* gamepad, bool uiCapturesKeyboard = false);

    void TriggerBuffer(std::string_view action, float durationSec) noexcept;
    [[nodiscard]] bool ConsumeBuffered(std::string_view action) noexcept;

    [[nodiscard]] bool IsDown(std::string_view action) const noexcept;
    [[nodiscard]] bool IsPressed(std::string_view action) const noexcept;
    [[nodiscard]] float GetAxis(std::string_view axis) const noexcept;

    void ResetTransient() noexcept;
    void Clear() noexcept;

private:
    std::unordered_map<std::string, ActionBinding> actions_{};
    std::unordered_map<std::string, AxisBinding> axes_{};
};

} // namespace bgl::core

#endif // BGL_CORE_INPUTACTIONMAP_HPP
