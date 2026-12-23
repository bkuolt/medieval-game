/**
 * @file SaveManager.cpp
 * @brief Atomic JSON save/load for track records.
 */
#include "app/SaveManager.hpp"
#include "core/Log.hpp"
#include <fstream>
#include <nlohmann/json.hpp>

namespace racer::app {

SaveManager::SaveManager(std::filesystem::path savePath) : savePath_{std::move(savePath)} {}

void SaveManager::Load() {
    records_.clear();
    std::ifstream ifs{savePath_};
    if (!ifs.is_open()) {
        return;
    }
    try {
        nlohmann::json j;
        ifs >> j;
        if (j.contains("tracks") && j.at("tracks").is_object()) {
            for (const auto& [id, val] : j.at("tracks").items()) {
                TrackRecord rec{};
                rec.bestTotalTimeSec = val.value("bestTotalTimeSec", 0.0);
                rec.bestLapTimeSec = val.value("bestLapTimeSec", 0.0);
                rec.bestDriftPts = val.value("bestDriftPts", 0);
                records_.emplace(id, rec);
            }
        }
    } catch (const std::exception& e) {
        BGL_LOG_WARN("Failed reading records '{}': {}", savePath_.string(), e.what());
    }
}

bool SaveManager::Save() const {
    try {
        if (savePath_.has_parent_path()) {
            std::error_code ec{};
            std::filesystem::create_directories(savePath_.parent_path(), ec);
        }
        nlohmann::json root{};
        root["version"] = 1;
        nlohmann::json tracksObj = nlohmann::json::object();
        for (const auto& [id, rec] : records_) {
            tracksObj[id] = {
                {"bestTotalTimeSec", rec.bestTotalTimeSec},
                {"bestLapTimeSec", rec.bestLapTimeSec},
                {"bestDriftPts", rec.bestDriftPts},
            };
        }
        root["tracks"] = std::move(tracksObj);

        const std::filesystem::path tmpPath{savePath_.string() + ".tmp"};
        {
            std::ofstream ofs{tmpPath, std::ios::binary | std::ios::trunc};
            if (!ofs.is_open()) {
                return false;
            }
            ofs << root.dump(2) << '\n';
            ofs.flush();
            if (!ofs.good()) {
                return false;
            }
        }
        std::filesystem::rename(tmpPath, savePath_);
        return true;
    } catch (const std::exception& e) {
        BGL_LOG_ERROR("Failed saving records '{}': {}", savePath_.string(), e.what());
        return false;
    }
}

TrackRecord SaveManager::GetRecord(std::string_view trackId) const {
    const auto it{records_.find(std::string{trackId})};
    return (it != records_.end()) ? it->second : TrackRecord{};
}

bool SaveManager::SubmitResult(std::string_view trackId, double totalTimeSec, double bestLapSec, int32_t driftPts) {
    auto& rec{records_[std::string{trackId}]};
    bool newRecord{false};

    if (totalTimeSec > 0.0 && (rec.bestTotalTimeSec <= 0.0 || totalTimeSec < rec.bestTotalTimeSec)) {
        rec.bestTotalTimeSec = totalTimeSec;
        newRecord = true;
    }
    if (bestLapSec > 0.0 && (rec.bestLapTimeSec <= 0.0 || bestLapSec < rec.bestLapTimeSec)) {
        rec.bestLapTimeSec = bestLapSec;
    }
    if (driftPts > rec.bestDriftPts) {
        rec.bestDriftPts = driftPts;
    }

    (void)Save();
    return newRecord;
}

UserSettings SaveManager::LoadUserSettings(const std::filesystem::path& path) {
    UserSettings s{};
    std::ifstream ifs{path};
    if (!ifs.is_open()) {
        return s;
    }
    try {
        nlohmann::json j;
        ifs >> j;
        s.qualityPreset = j.value("qualityPreset", s.qualityPreset);
        s.msaaSamples = j.value("msaaSamples", s.msaaSamples);
        s.fullscreen = j.value("fullscreen", s.fullscreen);
        s.manualGearbox = j.value("manualGearbox", s.manualGearbox);
        s.aiDifficulty = j.value("aiDifficulty", s.aiDifficulty);
        s.absEnabled = j.value("absEnabled", s.absEnabled);
        s.tcsEnabled = j.value("tcsEnabled", s.tcsEnabled);
        s.driftAssistEnabled = j.value("driftAssistEnabled", s.driftAssistEnabled);
        s.useMph = j.value("useMph", s.useMph);
        s.masterVol = j.value("masterVol", s.masterVol);
        s.engineVol = j.value("engineVol", s.engineVol);
        s.sfxVol = j.value("sfxVol", s.sfxVol);
        s.uiVol = j.value("uiVol", s.uiVol);
    } catch (const std::exception& e) {
        BGL_LOG_WARN("Failed reading settings '{}': {}", path.string(), e.what());
    }
    return s;
}

bool SaveManager::SaveUserSettings(const std::filesystem::path& path, const UserSettings& s) {
    try {
        if (path.has_parent_path()) {
            std::error_code ec{};
            std::filesystem::create_directories(path.parent_path(), ec);
        }
        nlohmann::json j{
            {"version", 1},
            {"qualityPreset", s.qualityPreset},
            {"msaaSamples", s.msaaSamples},
            {"fullscreen", s.fullscreen},
            {"manualGearbox", s.manualGearbox},
            {"aiDifficulty", s.aiDifficulty},
            {"absEnabled", s.absEnabled},
            {"tcsEnabled", s.tcsEnabled},
            {"driftAssistEnabled", s.driftAssistEnabled},
            {"useMph", s.useMph},
            {"masterVol", s.masterVol},
            {"engineVol", s.engineVol},
            {"sfxVol", s.sfxVol},
            {"uiVol", s.uiVol},
        };
        const std::filesystem::path tmpPath{path.string() + ".tmp"};
        {
            std::ofstream ofs{tmpPath, std::ios::binary | std::ios::trunc};
            if (!ofs.is_open()) {
                return false;
            }
            ofs << j.dump(2) << '\n';
            ofs.flush();
            if (!ofs.good()) {
                return false;
            }
        }
        std::filesystem::rename(tmpPath, path);
        return true;
    } catch (const std::exception& e) {
        BGL_LOG_ERROR("Failed saving settings '{}': {}", path.string(), e.what());
        return false;
    }
}

} // namespace racer::app
