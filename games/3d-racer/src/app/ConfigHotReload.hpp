/**
 * @file ConfigHotReload.hpp
 * @brief Lightweight 0.5 s filesystem timestamp watcher for car and track JSON configs.
 */
#ifndef RACER_APP_CONFIGHOTRELOAD_HPP
#define RACER_APP_CONFIGHOTRELOAD_HPP

#include <filesystem>

namespace racer::app {

struct ConfigReloadFlags {
    bool carChanged{false};
    bool trackChanged{false};
};

class ConfigHotReload {
public:
    void Watch(std::filesystem::path carPath, std::filesystem::path trackPath);
    [[nodiscard]] ConfigReloadFlags Poll(float dt) noexcept;

private:
    std::filesystem::path carPath_{};
    std::filesystem::path trackPath_{};
    std::filesystem::file_time_type carMtime_{};
    std::filesystem::file_time_type trackMtime_{};
    bool carValid_{false};
    bool trackValid_{false};
    float pollTimerSec_{0.0f};
};

} // namespace racer::app

#endif // RACER_APP_CONFIGHOTRELOAD_HPP
