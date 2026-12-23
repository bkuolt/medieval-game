/**
 * @file GhostRecorder.hpp
 * @brief 15 Hz best-lap ghost recorder, binary serializer (data/ghosts/<trackId>.ghost), and smooth playback sampler.
 */
#ifndef RACER_SIM_GHOSTRECORDER_HPP
#define RACER_SIM_GHOSTRECORDER_HPP

#include "sim/RacerTypes.hpp"
#include <filesystem>
#include <optional>
#include <vector>

namespace racer::sim {

class GhostRecorder {
public:
    static constexpr float kSampleIntervalSec{1.0f / 15.0f};
    static constexpr float kSplitSpacingM{10.0f};

    void ResetRecording() noexcept;
    void RecordStep(float dt, float lapTimeSec, const ArcadeCarState& carState);
    void RecordStepWithS(float dt, float lapTimeSec, float trackS, const ArcadeCarState& carState);

    /// Commits current lap samples as the new best ghost if faster than existing best (or if none exists).
    /// Returns true if a new best ghost was set.
    bool CommitLapIfBest(double lapTimeSec);

    [[nodiscard]] bool SaveToFile(const std::filesystem::path& path) const;
    [[nodiscard]] bool LoadFromFile(const std::filesystem::path& path);

    [[nodiscard]] bool HasPlaybackGhost() const noexcept { return !bestSamples_.empty(); }
    [[nodiscard]] double GetBestLapTimeSec() const noexcept { return bestLapTimeSec_; }
    [[nodiscard]] const std::vector<GhostSample>& GetBestSamples() const noexcept { return bestSamples_; }
    [[nodiscard]] const std::vector<float>& GetSplitTimesAt10m() const noexcept { return splitTimeAt10m_; }
    [[nodiscard]] std::optional<float> SampleTimeAtS(float s) const noexcept;

    [[nodiscard]] std::optional<GhostSample> SamplePlayback(float lapTimeSec) const noexcept;

private:
    std::vector<GhostSample> currentSamples_{};
    std::vector<GhostSample> bestSamples_{};
    std::vector<float> currentSplitAt10m_{};
    std::vector<float> splitTimeAt10m_{};
    double bestLapTimeSec_{0.0};
    float sampleAccumSec_{0.0f};
};

} // namespace racer::sim

#endif // RACER_SIM_GHOSTRECORDER_HPP
