/**
 * @file SaveManager.hpp
 * @brief Atomic JSON persistence for per-track Time-Trial best lap, total race time, and drift highscores.
 */
#ifndef RACER_APP_SAVEMANAGER_HPP
#define RACER_APP_SAVEMANAGER_HPP

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace racer::app {

struct TrackRecord {
    double bestTotalTimeSec{0.0};
    double bestLapTimeSec{0.0};
    int32_t bestDriftPts{0};
};

class SaveManager {
public:
    explicit SaveManager(std::filesystem::path savePath = "games/3d-racer/data/records.json");

    void Load();
    bool Save() const;

    [[nodiscard]] TrackRecord GetRecord(std::string_view trackId) const;
    bool SubmitResult(std::string_view trackId, double totalTimeSec, double bestLapSec, int32_t driftPts);

private:
    std::filesystem::path savePath_{};
    std::unordered_map<std::string, TrackRecord> records_{};
};

} // namespace racer::app

#endif // RACER_APP_SAVEMANAGER_HPP
