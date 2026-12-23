/**
 * @file FrameStats.hpp
 * @brief Zero-allocation EMA FPS/frame-time smoother and fixed-capacity sparkline history buffer.
 */
#ifndef BGL_CORE_FRAMESTATS_HPP
#define BGL_CORE_FRAMESTATS_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace bgl::core {

/**
 * @class FrameStats
 * @brief Tracks smoothed FPS, smoothed frame time (ms), and bounded sparkline histories with zero per-frame allocs.
 */
class FrameStats {
public:
    static constexpr size_t kDefaultHistorySize = 64u;

    explicit FrameStats(size_t historyCapacity = kDefaultHistorySize, float sampleIntervalSec = 0.06f) noexcept
        : capacity_{std::max<size_t>(1u, historyCapacity)}, sampleIntervalSec_{std::max(0.0f, sampleIntervalSec)} {
        fpsHistory_.reserve(capacity_);
        frameMsHistory_.reserve(capacity_);
    }

    void Reset() noexcept {
        smoothedFps_ = 60.0f;
        smoothedFrameMs_ = 16.6667f;
        sampleAccum_ = sampleIntervalSec_;
        fpsHistory_.clear();
        frameMsHistory_.clear();
        hasFirstSample_ = false;
    }

    void RecordFrame(float dtSec) noexcept {
        if (!std::isfinite(dtSec) || dtSec <= 0.0f) {
            return;
        }
        const float safeDt{std::max(dtSec, 1e-5f)};
        const float instMs{safeDt * 1000.0f};
        const float instFps{std::clamp(1.0f / safeDt, 1.0f, 1000.0f)};

        if (!hasFirstSample_) {
            smoothedFps_ = instFps;
            smoothedFrameMs_ = instMs;
            hasFirstSample_ = true;
        } else {
            constexpr float kAlpha{0.1f};
            smoothedFps_ += (instFps - smoothedFps_) * kAlpha;
            smoothedFrameMs_ += (instMs - smoothedFrameMs_) * kAlpha;
        }

        sampleAccum_ += safeDt;
        if (sampleAccum_ >= sampleIntervalSec_) {
            sampleAccum_ = 0.0f;
            PushSample(fpsHistory_, instFps);
            PushSample(frameMsHistory_, instMs);
        }
    }

    [[nodiscard]] float SmoothedFps() const noexcept { return smoothedFps_; }
    [[nodiscard]] float SmoothedFrameMs() const noexcept { return smoothedFrameMs_; }
    [[nodiscard]] std::span<const float> FpsHistory() const noexcept { return fpsHistory_; }
    [[nodiscard]] std::span<const float> FrameMsHistory() const noexcept { return frameMsHistory_; }

private:
    void PushSample(std::vector<float>& buf, float value) noexcept {
        if (buf.size() < capacity_) {
            buf.push_back(value);
        } else {
            std::copy(buf.begin() + 1, buf.end(), buf.begin());
            buf.back() = value;
        }
    }

    size_t capacity_{kDefaultHistorySize};
    float sampleIntervalSec_{0.06f};
    float sampleAccum_{0.06f};
    float smoothedFps_{60.0f};
    float smoothedFrameMs_{16.6667f};
    bool hasFirstSample_{false};
    std::vector<float> fpsHistory_{};
    std::vector<float> frameMsHistory_{};
};

} // namespace bgl::core

#endif // BGL_CORE_FRAMESTATS_HPP
