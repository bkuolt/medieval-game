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

struct UserSettings {
    int32_t qualityPreset{1}; ///< 0=Low, 1=Balanced, 2=High, 3=Ultra
    uint32_t msaaSamples{1};
    bool fullscreen{true};
    bool manualGearbox{false};
    int32_t aiDifficulty{1}; ///< 0=Easy, 1=Normal, 2=Pro, 3=Ace
    bool absEnabled{true};
    bool tcsEnabled{true};
    bool driftAssistEnabled{true};
    bool useMph{false};
    float masterVol{0.85f};
    float engineVol{0.80f};
    float sfxVol{0.85f};
    float uiVol{0.75f};
};

class SaveManager {
public:
    explicit SaveManager(std::filesystem::path savePath = "games/3d-racer/data/records.json");

    void Load();
    bool Save() const;

    [[nodiscard]] TrackRecord GetRecord(std::string_view trackId) const;
    bool SubmitResult(std::string_view trackId, double totalTimeSec, double bestLapSec, int32_t driftPts);

    [[nodiscard]] static UserSettings LoadUserSettings(const std::filesystem::path& path);
    static bool SaveUserSettings(const std::filesystem::path& path, const UserSettings& s);

private:
    std::filesystem::path savePath_{};
    std::unordered_map<std::string, TrackRecord> records_{};
};

} // namespace racer::app

#endif // RACER_APP_SAVEMANAGER_HPP
