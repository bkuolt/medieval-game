/**
 * @file GameTypes.hpp
 * @brief Platform-neutral shared input, command, and snapshot data contracts for medieval::sim.
 */
#ifndef MEDIEVAL_SIM_GAMETYPES_HPP
#define MEDIEVAL_SIM_GAMETYPES_HPP

#include <cstdint>
#include <glm/glm.hpp>

namespace medieval::sim {

/**
 * @struct RtsInputState
 * @brief Platform-agnostic RTS camera and pointer input snapshot populated per frame.
 */
struct RtsInputState {
    glm::vec2 moveAxes{0.0f, 0.0f};     ///< X: strafe (A/D, Left/Right), Y: forward/back (W/S, Up/Down).
    float rotateAxis{0.0f};             ///< Yaw orbit axis (Q/E).
    bool fastPan{false};                ///< Shift modifier for doubled pan speed.
    glm::vec2 mouseScreenPx{0.0f, 0.0f};///< Cursor position in window pixels.
    glm::vec2 mouseNdc{0.0f, 0.0f};     ///< Cursor position in normalized device coordinates [-1, 1].
    glm::vec2 mouseDeltaPx{0.0f, 0.0f}; ///< Relative cursor movement since previous frame.
    float wheelDelta{0.0f};             ///< Accumulated mouse wheel scroll delta.
    bool lmbDown{false};
    bool rmbDown{false};
    bool mmbDown{false};
    bool lmbClicked{false};
    bool rmbClicked{false};
    bool rotateBuildingPressed{false};
    bool buildMenuPressed{false};
    bool debugPressed{false};
    bool pausePressed{false};
    bool escapePressed{false};
};

/**
 * @brief Computes a drag-filtered click flag given pointer movement distance in pixels.
 */
[[nodiscard]] bool IsShortClick(float dragDistancePx, float thresholdPx = 5.0f) noexcept;

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_GAMETYPES_HPP
