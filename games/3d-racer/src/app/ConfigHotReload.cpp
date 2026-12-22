/**
 * @file ConfigHotReload.cpp
 * @brief Polling implementation for JSON hot-reload.
 */
#include "app/ConfigHotReload.hpp"

namespace racer::app {

void ConfigHotReload::Watch(std::filesystem::path carPath, std::filesystem::path trackPath) {
    carPath_ = std::move(carPath);
    trackPath_ = std::move(trackPath);
    std::error_code ec{};
    carValid_ = std::filesystem::exists(carPath_, ec);
    if (carValid_) {
        carMtime_ = std::filesystem::last_write_time(carPath_, ec);
    }
    trackValid_ = std::filesystem::exists(trackPath_, ec);
    if (trackValid_) {
        trackMtime_ = std::filesystem::last_write_time(trackPath_, ec);
    }
    pollTimerSec_ = 0.0f;
}

ConfigReloadFlags ConfigHotReload::Poll(float dt) noexcept {
    ConfigReloadFlags flags{};
    pollTimerSec_ += dt;
    if (pollTimerSec_ < 0.5f) {
        return flags;
    }
    pollTimerSec_ = 0.0f;

    std::error_code ec{};
    if (!carPath_.empty() && std::filesystem::exists(carPath_, ec)) {
        const auto mtime{std::filesystem::last_write_time(carPath_, ec)};
        if (!ec && (!carValid_ || mtime != carMtime_)) {
            carValid_ = true;
            carMtime_ = mtime;
            flags.carChanged = true;
        }
    }
    if (!trackPath_.empty() && std::filesystem::exists(trackPath_, ec)) {
        const auto mtime{std::filesystem::last_write_time(trackPath_, ec)};
        if (!ec && (!trackValid_ || mtime != trackMtime_)) {
            trackValid_ = true;
            trackMtime_ = mtime;
            flags.trackChanged = true;
        }
    }
    return flags;
}

} // namespace racer::app
