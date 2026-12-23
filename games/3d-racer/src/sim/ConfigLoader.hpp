/**
 * @file ConfigLoader.hpp
 * @brief JSON loader & validator for CarConfig and TrackDef.
 */
#ifndef RACER_SIM_CONFIGLOADER_HPP
#define RACER_SIM_CONFIGLOADER_HPP

#include "core/Types.hpp"
#include "sim/RacerTypes.hpp"
#include <filesystem>

namespace racer::sim {

class ConfigLoader {
public:
    [[nodiscard]] static bgl::core::Result<CarConfig> LoadCarConfig(const std::filesystem::path& path);
    [[nodiscard]] static bgl::core::Result<TrackDef> LoadTrackDef(const std::filesystem::path& path);
    [[nodiscard]] static bgl::core::Result<void> ValidateCarConfig(const CarConfig& cfg);
    [[nodiscard]] static bgl::core::Result<void> ValidateTrackDef(const TrackDef& track);
    /// Reverses a track definition (control points, banking, curbs, barriers, boost pads, sectors) in-place.
    static void ReverseTrackDef(TrackDef& track);
};

} // namespace racer::sim

#endif // RACER_SIM_CONFIGLOADER_HPP
