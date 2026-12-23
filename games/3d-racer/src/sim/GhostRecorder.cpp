/**
 * @file GhostRecorder.cpp
 * @brief 15 Hz ghost recording, binary file persistence, and interpolated playback.
 */
#include "sim/GhostRecorder.hpp"
#include "sim/ArcadeCar.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>

namespace racer::sim {

namespace {

constexpr uint32_t kGhostMagic{0x474C4742u}; // "BGLG"
constexpr uint32_t kGhostVersionV1{1u};
constexpr uint32_t kGhostVersion{2u};

struct GhostFileHeader {
    uint32_t magic{kGhostMagic};
    uint32_t version{kGhostVersion};
    double bestLapTimeSec{0.0};
    uint32_t sampleCount{0};
    uint32_t splitCount{0};
};

} // namespace

void GhostRecorder::ResetRecording() noexcept {
    currentSamples_.clear();
    currentSplitAt10m_.clear();
    sampleAccumSec_ = 0.0f;
}

void GhostRecorder::RecordStep(float dt, float lapTimeSec, const ArcadeCarState& carState) {
    RecordStepWithS(dt, lapTimeSec, carState.s, carState);
}

void GhostRecorder::RecordStepWithS(float dt, float lapTimeSec, float trackS, const ArcadeCarState& carState) {
    if (!std::isfinite(dt) || dt <= 0.0f) {
        return;
    }
    // Fill 10 m split-time bins monotonically as the car progresses forward along s
    if (std::isfinite(trackS) && trackS >= 0.0f && std::isfinite(lapTimeSec) && lapTimeSec >= 0.0f) {
        const size_t bin{static_cast<size_t>(std::floor(trackS / kSplitSpacingM))};
        if (bin < 2000u) {
            if (bin >= currentSplitAt10m_.size()) {
                const float prevT{currentSplitAt10m_.empty() ? 0.0f : currentSplitAt10m_.back()};
                const size_t oldSz{currentSplitAt10m_.size()};
                currentSplitAt10m_.resize(bin + 1u, -1.0f);
                const float span{static_cast<float>(std::max<size_t>(1u, bin + 1u - oldSz))};
                for (size_t k{oldSz}; k <= bin; ++k) {
                    const float frac{static_cast<float>(k + 1u - oldSz) / span};
                    currentSplitAt10m_[k] = glm::mix(prevT, lapTimeSec, frac);
                }
            }
        }
    }

    sampleAccumSec_ += dt;
    if (currentSamples_.empty() || sampleAccumSec_ >= kSampleIntervalSec) {
        sampleAccumSec_ = std::fmod(sampleAccumSec_, kSampleIntervalSec);
        currentSamples_.push_back(GhostSample{
            .timeSec = lapTimeSec,
            .pos = carState.worldPos,
            .yawRad = carState.yawRad,
            .pitchRad = carState.chassisPitchRad,
            .rollRad = carState.chassisRollRad,
            .speedKmh = carState.speedKmh,
        });
    }
}

bool GhostRecorder::CommitLapIfBest(double lapTimeSec) {
    if (lapTimeSec <= 0.0 || currentSamples_.size() < 2u) {
        ResetRecording();
        return false;
    }
    if (bestSamples_.empty() || bestLapTimeSec_ <= 0.0 || lapTimeSec < bestLapTimeSec_) {
        bestLapTimeSec_ = lapTimeSec;
        bestSamples_ = currentSamples_;
        splitTimeAt10m_ = currentSplitAt10m_;
        ResetRecording();
        return true;
    }
    ResetRecording();
    return false;
}

bool GhostRecorder::SaveToFile(const std::filesystem::path& path) const {
    if (bestSamples_.empty()) {
        return false;
    }
    std::error_code ec{};
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream ofs{path, std::ios::binary | std::ios::trunc};
    if (!ofs.is_open()) {
        return false;
    }
    const GhostFileHeader hdr{
        .magic = kGhostMagic,
        .version = kGhostVersion,
        .bestLapTimeSec = bestLapTimeSec_,
        .sampleCount = static_cast<uint32_t>(bestSamples_.size()),
        .splitCount = static_cast<uint32_t>(splitTimeAt10m_.size()),
    };
    ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    ofs.write(reinterpret_cast<const char*>(bestSamples_.data()),
              static_cast<std::streamsize>(bestSamples_.size() * sizeof(GhostSample)));
    if (!splitTimeAt10m_.empty()) {
        ofs.write(reinterpret_cast<const char*>(splitTimeAt10m_.data()),
                  static_cast<std::streamsize>(splitTimeAt10m_.size() * sizeof(float)));
    }
    return ofs.good();
}

bool GhostRecorder::LoadFromFile(const std::filesystem::path& path) {
    std::ifstream ifs{path, std::ios::binary};
    if (!ifs.is_open()) {
        return false;
    }
    GhostFileHeader hdr{};
    ifs.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (!ifs.good() || hdr.magic != kGhostMagic ||
        (hdr.version != kGhostVersionV1 && hdr.version != kGhostVersion) || hdr.sampleCount == 0u ||
        hdr.sampleCount > 200000u) {
        return false;
    }
    std::vector<GhostSample> loaded(hdr.sampleCount);
    ifs.read(reinterpret_cast<char*>(loaded.data()),
             static_cast<std::streamsize>(loaded.size() * sizeof(GhostSample)));
    if (!ifs.good()) {
        return false;
    }
    std::vector<float> loadedSplits{};
    if (hdr.version >= kGhostVersion && hdr.splitCount > 0u && hdr.splitCount <= 2000u) {
        loadedSplits.resize(hdr.splitCount);
        ifs.read(reinterpret_cast<char*>(loadedSplits.data()),
                 static_cast<std::streamsize>(loadedSplits.size() * sizeof(float)));
        if (!ifs.good()) {
            loadedSplits.clear();
        }
    }
    bestLapTimeSec_ = hdr.bestLapTimeSec;
    bestSamples_ = std::move(loaded);
    splitTimeAt10m_ = std::move(loadedSplits);
    return true;
}

std::optional<float> GhostRecorder::SampleTimeAtS(float s) const noexcept {
    if (splitTimeAt10m_.empty() || !std::isfinite(s) || s < 0.0f) {
        return std::nullopt;
    }
    const float fIdx{s / kSplitSpacingM};
    const size_t i0{static_cast<size_t>(std::floor(fIdx))};
    if (i0 >= splitTimeAt10m_.size()) {
        return splitTimeAt10m_.back();
    }
    const size_t i1{std::min(i0 + 1u, splitTimeAt10m_.size() - 1u)};
    const float frac{std::clamp(fIdx - static_cast<float>(i0), 0.0f, 1.0f)};
    const float t0{splitTimeAt10m_[i0]};
    const float t1{splitTimeAt10m_[i1]};
    if (t0 < 0.0f || t1 < 0.0f) {
        return std::nullopt;
    }
    return glm::mix(t0, t1, frac);
}

std::optional<GhostSample> GhostRecorder::SamplePlayback(float lapTimeSec) const noexcept {
    if (bestSamples_.empty()) {
        return std::nullopt;
    }
    if (lapTimeSec <= bestSamples_.front().timeSec) {
        return bestSamples_.front();
    }
    if (lapTimeSec >= bestSamples_.back().timeSec) {
        return bestSamples_.back();
    }
    auto it{std::lower_bound(bestSamples_.begin(), bestSamples_.end(), lapTimeSec,
                             [](const GhostSample& s, float t) { return s.timeSec < t; })};
    if (it == bestSamples_.begin()) {
        return *it;
    }
    const auto& b{*it};
    const auto& a{*std::prev(it)};
    const size_t idxB{static_cast<size_t>(std::distance(bestSamples_.begin(), it))};
    const size_t idxA{idxB - 1u};
    const size_t idxPrev{(idxA > 0u) ? (idxA - 1u) : 0u};
    const size_t idxNext{std::min(idxB + 1u, bestSamples_.size() - 1u)};
    const glm::vec3& p0{bestSamples_[idxPrev].pos};
    const glm::vec3& p1{a.pos};
    const glm::vec3& p2{b.pos};
    const glm::vec3& p3{bestSamples_[idxNext].pos};
    const float span{std::max(1e-5f, b.timeSec - a.timeSec)};
    const float t{std::clamp((lapTimeSec - a.timeSec) / span, 0.0f, 1.0f)};
    const float t2{t * t};
    const float t3{t2 * t};
    // Uniform Catmull-Rom spline eliminates linear faceting of 15 Hz ghost samples at 120+ FPS
    const glm::vec3 smoothPos{0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                      (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3)};
    return GhostSample{
        .timeSec = lapTimeSec,
        .pos = smoothPos,
        .yawRad = ArcadeCar::WrapAnglePi(a.yawRad + ArcadeCar::WrapAnglePi(b.yawRad - a.yawRad) * t),
        .pitchRad = glm::mix(a.pitchRad, b.pitchRad, t),
        .rollRad = glm::mix(a.rollRad, b.rollRad, t),
        .speedKmh = glm::mix(a.speedKmh, b.speedKmh, t),
    };
}

} // namespace racer::sim
