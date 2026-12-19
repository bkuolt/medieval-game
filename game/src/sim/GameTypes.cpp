/**
 * @file GameTypes.cpp
 * @brief Implementation of platform-neutral helper routines for medieval::sim.
 */
#include "sim/GameTypes.hpp"

namespace medieval::sim {

bool IsShortClick(float dragDistancePx, float thresholdPx) noexcept {
    return dragDistancePx < thresholdPx;
}

} // namespace medieval::sim
