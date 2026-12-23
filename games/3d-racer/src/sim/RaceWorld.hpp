/**
 * @file RaceWorld.hpp
 * @brief Top-level deterministic pure-C++ simulation world owning TrackSpline, ArcadeCar, 5 AI Rivals,
 *        GhostRecorder, Slipstream, Car-to-Car Bump, RaceSession, and event queue.
 */
#ifndef RACER_SIM_RACEWORLD_HPP
#define RACER_SIM_RACEWORLD_HPP

#include "core/Types.hpp"
#include "sim/AiRivalController.hpp"
#include "sim/ArcadeCar.hpp"
#include "sim/GhostRecorder.hpp"
#include "sim/RaceSession.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <filesystem>
#include <span>
#include <vector>

namespace racer::sim {

struct RacerStandingEntry {
    int32_t position{1};
    std::string name{};
    std::string carClass{};
    double totalProgressS{0.0};
    float gapSec{0.0f};
    int32_t gpPoints{0};
    bool isPlayer{false};
};

class RaceWorld {
public:
    bgl::core::Result<void> Initialize(const CarConfig& carCfg, const TrackDef& trackDef, int32_t totalLaps = 3);

    /// Zero-allocation in-place reset back to countdown at s = 2.0 m (P6 grid).
    void ResetRace() noexcept;

    void Step(float dt, const CarControlInput& input);

    void UpdateCarConfig(const CarConfig& carCfg) noexcept {
        carConfig_ = carCfg;
        car_.SetConfig(carCfg);
    }

    void SetWetWeather(bool isRain) noexcept {
        targetWetness_ = isRain ? 1.0f : 0.0f;
        if (!dynamicWeather_) {
            weatherWetness_ = targetWetness_;
            wetGripFactor_ = 1.0f - 0.14f * weatherWetness_;
            car_.SetWetGripFactor(wetGripFactor_);
        }
    }
    void SetDynamicWeather(bool enabled) noexcept { dynamicWeather_ = enabled; }
    [[nodiscard]] float GetWeatherWetness() const noexcept { return weatherWetness_; }

    void SetGameMode(GameMode mode) noexcept {
        gameMode_ = mode;
        session_.SetTimeTrialMode(mode == GameMode::TimeTrial);
    }
    void SetRollingStart(bool enabled) noexcept {
        rollingStart_ = enabled;
        session_.SetRollingStart(enabled);
    }
    void SetAiDifficulty(AiDifficulty diff) noexcept { rivals_.SetDifficulty(diff); }
    [[nodiscard]] AiDifficulty GetAiDifficulty() const noexcept { return rivals_.GetDifficulty(); }
    [[nodiscard]] bool IsStartGhostActive() const noexcept {
        return session_.GetState().phase == RacePhase::Racing && session_.GetState().totalRaceTimeSec < 2.5;
    }
    [[nodiscard]] GameMode GetGameMode() const noexcept { return gameMode_; }
    [[nodiscard]] float GetEliminatorTimerSec() const noexcept { return eliminatorTimerSec_; }
    [[nodiscard]] int32_t GetEliminatorActiveCount() const noexcept { return eliminatorActiveCount_; }
    [[nodiscard]] bool IsPlayerEliminated() const noexcept { return playerEliminated_; }
    [[nodiscard]] int32_t GetGrandPrixPoints() const noexcept { return gpPoints_; }
    [[nodiscard]] int32_t GetGrandPrixRound() const noexcept { return gpRound_; }
    [[nodiscard]] const std::array<int32_t, 6>& GetGrandPrixAllPoints() const noexcept { return gpStandingsPts_; }
    [[nodiscard]] std::vector<RacerStandingEntry> GetStandings() const;
    void AdvanceGrandPrixStandings() noexcept {
        static constexpr std::array<int32_t, 6> kPts{10, 6, 4, 3, 2, 1};
        const auto standings{GetStandings()};
        for (const auto& entry : standings) {
            const size_t posIdx{static_cast<size_t>(std::clamp(entry.position - 1, 0, 5))};
            if (entry.isPlayer) {
                gpStandingsPts_[0] += kPts[posIdx];
                gpPoints_ = gpStandingsPts_[0];
            } else {
                for (const auto& rv : rivals_.GetRivals()) {
                    if (rv.profile.name == entry.name) {
                        const size_t slot{static_cast<size_t>(std::clamp(rv.id + 1, 1, 5))};
                        gpStandingsPts_[slot] += kPts[posIdx];
                        break;
                    }
                }
            }
        }
        ++gpRound_;
    }
    void AdvanceGrandPrix(int32_t finishPos) noexcept {
        static constexpr std::array<int32_t, 6> kPts{10, 6, 4, 3, 2, 1};
        const size_t idx{static_cast<size_t>(std::clamp(finishPos - 1, 0, 5))};
        gpPoints_ += kPts[idx];
        gpStandingsPts_[0] = gpPoints_;
        ++gpRound_;
    }
    void ResetGrandPrix() noexcept {
        gpPoints_ = 0;
        gpStandingsPts_.fill(0);
        gpRound_ = 0;
    }

    void SetGhostDirectory(const std::filesystem::path& dir) {
        ghostDir_ = dir;
        if (!trackDef_.id.empty()) {
            (void)ghost_.LoadFromFile(ghostDir_ / (trackDef_.id + ".ghost"));
        }
    }

    void SetGhostEnabled(bool enabled) noexcept { ghostEnabled_ = enabled; }
    [[nodiscard]] bool IsGhostEnabled() const noexcept { return ghostEnabled_; }

    [[nodiscard]] const CarConfig& GetCarConfig() const noexcept { return carConfig_; }
    [[nodiscard]] const TrackDef& GetTrackDef() const noexcept { return trackDef_; }
    [[nodiscard]] const TrackSpline& GetTrack() const noexcept { return track_; }
    [[nodiscard]] const ArcadeCarState& GetCarState() const noexcept { return car_.GetState(); }
    [[nodiscard]] const ArcadeCarState& GetPrevCarState() const noexcept { return prevCarState_; }
    [[nodiscard]] const RaceSessionState& GetSessionState() const noexcept { return session_.GetState(); }
    [[nodiscard]] const std::array<AiRivalEntity, AiRivalController::kNumRivals>& GetRivals() const noexcept {
        return rivals_.GetRivals();
    }
    [[nodiscard]] const GhostRecorder& GetGhostRecorder() const noexcept { return ghost_; }
    [[nodiscard]] std::optional<GhostSample> GetCurrentGhostPose() const noexcept {
        if (!ghostEnabled_ || !ghost_.HasPlaybackGhost()) {
            return std::nullopt;
        }
        return ghost_.SamplePlayback(static_cast<float>(session_.GetState().currentLapTimeSec));
    }
    [[nodiscard]] std::span<const SimEvent> GetLastEvents() const noexcept { return events_; }
    void ClearEvents() noexcept { events_.clear(); }

private:
    CarConfig carConfig_{};
    TrackDef trackDef_{};
    TrackSpline track_{};
    ArcadeCar car_{};
    ArcadeCarState prevCarState_{};
    AiRivalController rivals_{};
    GhostRecorder ghost_{};
    std::filesystem::path ghostDir_{"data/ghosts"};
    bool ghostEnabled_{true};
    RaceSession session_{};
    int32_t totalLaps_{3};
    GameMode gameMode_{GameMode::ArcadeRace};
    int32_t gpPoints_{0};
    std::array<int32_t, 6> gpStandingsPts_{0, 0, 0, 0, 0, 0};
    int32_t gpRound_{0};
    bool rollingStart_{false};
    bool dynamicWeather_{false};
    float weatherWetness_{0.0f};
    float targetWetness_{0.0f};
    float wetGripFactor_{1.0f};
    float eliminatorTimerSec_{20.0f};
    int32_t eliminatorActiveCount_{6};
    bool playerEliminated_{false};
    std::array<bool, AiRivalController::kNumRivals> rivalEliminated_{};
    double playerProgressS_{2.0};
    float bumpCooldownSec_{0.0f};
    std::vector<SimEvent> events_{};
};

} // namespace racer::sim

#endif // RACER_SIM_RACEWORLD_HPP
