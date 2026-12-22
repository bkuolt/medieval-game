/**
 * @file TrackSpline.cpp
 * @brief Centripetal Catmull-Rom track spline (Barry-Goldman), 1 m uniform arc-length LUT, and 2D spatial grid.
 */
#include "sim/TrackSpline.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace racer::sim {

namespace {

[[nodiscard]] glm::vec3 SafeNormalize(const glm::vec3& v, const glm::vec3& fallback) noexcept {
    const float lenSq{glm::dot(v, v)};
    if (lenSq > 1e-10f) {
        return v * (1.0f / std::sqrt(lenSq));
    }
    return fallback;
}

/// Centripetal Catmull-Rom (alpha = 0.5) via Barry-Goldman pyramid for u in [0, 1].
[[nodiscard]] glm::vec3 EvalCentripetalCatmullRom(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2,
                                                  const glm::vec3& p3, float u) noexcept {
    auto knotStep = [](const glm::vec3& a, const glm::vec3& b) noexcept -> float {
        const float dist{glm::length(b - a)};
        return std::max(std::sqrt(std::max(dist, 1e-6f)), 1e-3f);
    };

    const float t0{0.0f};
    const float t1{t0 + knotStep(p0, p1)};
    const float t2{t1 + knotStep(p1, p2)};
    const float t3{t2 + knotStep(p2, p3)};
    const float t{t1 + std::clamp(u, 0.0f, 1.0f) * (t2 - t1)};

    auto lerpT = [](const glm::vec3& a, const glm::vec3& b, float ta, float tb, float tv) noexcept -> glm::vec3 {
        const float denom{tb - ta};
        if (std::abs(denom) < 1e-6f) {
            return a;
        }
        return ((tb - tv) / denom) * a + ((tv - ta) / denom) * b;
    };

    const glm::vec3 a1{lerpT(p0, p1, t0, t1, t)};
    const glm::vec3 a2{lerpT(p1, p2, t1, t2, t)};
    const glm::vec3 a3{lerpT(p2, p3, t2, t3, t)};
    const glm::vec3 b1{lerpT(a1, a2, t0, t2, t)};
    const glm::vec3 b2{lerpT(a2, a3, t1, t3, t)};
    return lerpT(b1, b2, t1, t2, t);
}

[[nodiscard]] float WeightedDistSq(const glm::vec3& a, const glm::vec3& b) noexcept {
    const float dx{a.x - b.x};
    const float dy{a.y - b.y};
    const float dz{a.z - b.z};
    return dx * dx + dz * dz + 4.0f * dy * dy;
}

} // namespace

bgl::core::Result<void> TrackSpline::Build(const std::vector<TrackControlPoint>& points,
                                           const std::vector<BoostPadDef>& boostPads) {
    if (points.size() < 6) {
        return std::unexpected("TrackSpline::Build requires at least 6 control points");
    }

    const size_t cpCount{points.size()};
    constexpr int kSubStepsPerSegment{32};
    const size_t denseCount{cpCount * kSubStepsPerSegment};

    struct DensePoint {
        glm::vec3 pos{};
        float arcLen{0.0f};
        float width{14.0f};
        float bankRad{0.0f};
        bool curbLeft{false};
        bool curbRight{false};
        BarrierType barrierLeft{BarrierType::ConcreteCyanWhite};
        BarrierType barrierRight{BarrierType::ConcreteCyanWhite};
        bool isElevatedBridge{false};
        bool isTunnel{false};
        float runoffWidthM{0.0f};
    };

    std::vector<DensePoint> dense{};
    dense.reserve(denseCount + 1);

    float cumLen{0.0f};
    for (size_t seg = 0; seg < cpCount; ++seg) {
        const auto& p0 = points[(seg + cpCount - 1) % cpCount];
        const auto& p1 = points[seg];
        const auto& p2 = points[(seg + 1) % cpCount];
        const auto& p3 = points[(seg + 2) % cpCount];

        for (int k = 0; k < kSubStepsPerSegment; ++k) {
            const float u{static_cast<float>(k) / static_cast<float>(kSubStepsPerSegment)};
            const glm::vec3 pos{EvalCentripetalCatmullRom(p0.pos, p1.pos, p2.pos, p3.pos, u)};
            if (!dense.empty()) {
                cumLen += glm::length(pos - dense.back().pos);
            }
            const bool secondHalf{u >= 0.5f};
            const auto& nearestCp{secondHalf ? p2 : p1};
            dense.push_back(DensePoint{
                .pos = pos,
                .arcLen = cumLen,
                .width = glm::mix(p1.width, p2.width, u),
                .bankRad = glm::radians(glm::mix(p1.bankDeg, p2.bankDeg, u)),
                .curbLeft = nearestCp.curbLeft,
                .curbRight = nearestCp.curbRight,
                .barrierLeft = nearestCp.barrierLeft,
                .barrierRight = nearestCp.barrierRight,
                .isElevatedBridge = nearestCp.isElevatedBridge,
                .isTunnel = nearestCp.isTunnel,
                .runoffWidthM = glm::mix(p1.runoffWidthM, p2.runoffWidthM, u),
            });
        }
    }

    // Close loop seamlessly back to dense[0]
    const float closingDist{glm::length(dense.front().pos - dense.back().pos)};
    totalLength_ = cumLen + closingDist;
    if (!std::isfinite(totalLength_) || totalLength_ < 16.0f) {
        return std::unexpected("TrackSpline total length is degenerate");
    }
    DensePoint closingPt{dense.front()};
    closingPt.arcLen = totalLength_;
    dense.push_back(closingPt);

    // Pass 2: Uniform arc-length resampling (~1.0 m spacing)
    const size_t sampleCount{std::max<size_t>(16u, static_cast<size_t>(std::floor(totalLength_)))};
    sampleSpacing_ = totalLength_ / static_cast<float>(sampleCount);
    samples_.clear();
    samples_.resize(sampleCount);

    size_t cursor{0};
    for (size_t i = 0; i < sampleCount; ++i) {
        const float targetS{static_cast<float>(i) * sampleSpacing_};
        while (cursor + 1 < dense.size() && dense[cursor + 1].arcLen < targetS) {
            ++cursor;
        }
        const auto& a = dense[cursor];
        const auto& b = dense[std::min(cursor + 1, dense.size() - 1)];
        const float segLen{std::max(b.arcLen - a.arcLen, 1e-6f)};
        const float t{std::clamp((targetS - a.arcLen) / segLen, 0.0f, 1.0f)};

        TrackSample& s = samples_[i];
        s.pos = glm::mix(a.pos, b.pos, t);
        s.width = glm::mix(a.width, b.width, t);
        s.bankRad = glm::mix(a.bankRad, b.bankRad, t);
        const auto& nearest{(t >= 0.5f) ? b : a};
        s.curbLeft = nearest.curbLeft;
        s.curbRight = nearest.curbRight;
        s.barrierLeft = nearest.barrierLeft;
        s.barrierRight = nearest.barrierRight;
        s.isElevatedBridge = nearest.isElevatedBridge;
        s.isTunnel = nearest.isTunnel;
        s.runoffWidthM = glm::mix(a.runoffWidthM, b.runoffWidthM, t);
    }

    // Compute right-handed banked frames (T, R, U) and signed horizontal curvature kappa
    constexpr glm::vec3 kWorldUp{0.0f, 1.0f, 0.0f};
    for (size_t i = 0; i < sampleCount; ++i) {
        const size_t prev{(i + sampleCount - 1) % sampleCount};
        const size_t next{(i + 1) % sampleCount};
        const glm::vec3 T{SafeNormalize(samples_[next].pos - samples_[prev].pos, glm::vec3{0.0f, 0.0f, -1.0f})};
        const glm::vec3 flatRight{SafeNormalize(glm::cross(T, kWorldUp), glm::vec3{1.0f, 0.0f, 0.0f})};
        const glm::vec3 flatUp{SafeNormalize(glm::cross(flatRight, T), kWorldUp)};

        const float cosB{std::cos(samples_[i].bankRad)};
        const float sinB{std::sin(samples_[i].bankRad)};
        const glm::vec3 R{SafeNormalize(flatRight * cosB - flatUp * sinB, flatRight)};
        const glm::vec3 U{SafeNormalize(glm::cross(R, T), flatUp)};

        samples_[i].tangent = T;
        samples_[i].right = R;
        samples_[i].up = U;
    }

    for (size_t i = 0; i < sampleCount; ++i) {
        const size_t prev{(i + sampleCount - 1) % sampleCount};
        const size_t next{(i + 1) % sampleCount};
        const glm::vec2 tPrev{samples_[prev].tangent.x, samples_[prev].tangent.z};
        const glm::vec2 tNext{samples_[next].tangent.x, samples_[next].tangent.z};
        const float lenP{glm::length(tPrev)};
        const float lenN{glm::length(tNext)};
        if (lenP > 1e-4f && lenN > 1e-4f) {
            const glm::vec2 a{tPrev / lenP};
            const glm::vec2 b{tNext / lenN};
            const float crossY{a.x * b.y - a.y * b.x};
            const float dotAB{std::clamp(glm::dot(a, b), -1.0f, 1.0f)};
            const float dAngle{std::atan2(crossY, dotAB)};
            samples_[i].curvature = dAngle / (2.0f * sampleSpacing_);
        }
    }

    // Build 25 m x 25 m 2D spatial grid for O(1) global projection lookups
    spatialGrid_.clear();
    for (size_t i = 0; i < sampleCount; ++i) {
        const int32_t cx{static_cast<int32_t>(std::floor(samples_[i].pos.x / kGridCellSizeM))};
        const int32_t cz{static_cast<int32_t>(std::floor(samples_[i].pos.z / kGridCellSizeM))};
        spatialGrid_[PackCellKey(cx, cz)].push_back(static_cast<uint32_t>(i));
    }

    boostPads_ = boostPads;
    for (auto& pad : boostPads_) {
        pad.sStart = WrapS(pad.sStart);
        pad.sEnd = WrapS(pad.sEnd);
    }

    return {};
}

float TrackSpline::WrapS(float s) const noexcept {
    if (totalLength_ <= 0.0f || !std::isfinite(s)) {
        return 0.0f;
    }
    float wrapped{std::fmod(s, totalLength_)};
    if (wrapped < 0.0f) {
        wrapped += totalLength_;
    }
    if (wrapped >= totalLength_) {
        wrapped = 0.0f;
    }
    return wrapped;
}

float TrackSpline::SignedDeltaS(float fromS, float toS) const noexcept {
    if (totalLength_ <= 0.0f) {
        return 0.0f;
    }
    const float d{WrapS(toS - fromS)};
    return (d >= 0.5f * totalLength_) ? (d - totalLength_) : d;
}

TrackSample TrackSpline::EvaluateAtS(float s) const noexcept {
    if (samples_.empty()) {
        return TrackSample{};
    }
    const float ws{WrapS(s)};
    const float fIdx{ws / sampleSpacing_};
    const size_t n{samples_.size()};
    const size_t i0{static_cast<size_t>(std::floor(fIdx)) % n};
    const size_t i1{(i0 + 1) % n};
    const float t{std::clamp(fIdx - std::floor(fIdx), 0.0f, 1.0f)};

    const auto& a = samples_[i0];
    const auto& b = samples_[i1];
    TrackSample out{};
    out.pos = glm::mix(a.pos, b.pos, t);
    out.tangent = SafeNormalize(glm::mix(a.tangent, b.tangent, t), a.tangent);
    out.bankRad = glm::mix(a.bankRad, b.bankRad, t);
    constexpr glm::vec3 kWorldUp{0.0f, 1.0f, 0.0f};
    const glm::vec3 flatRight{SafeNormalize(glm::cross(out.tangent, kWorldUp), a.right)};
    const glm::vec3 flatUp{SafeNormalize(glm::cross(flatRight, out.tangent), kWorldUp)};
    out.right = SafeNormalize(flatRight * std::cos(out.bankRad) - flatUp * std::sin(out.bankRad), flatRight);
    out.up = SafeNormalize(glm::cross(out.right, out.tangent), flatUp);
    out.width = glm::mix(a.width, b.width, t);
    out.curvature = glm::mix(a.curvature, b.curvature, t);
    const auto& nearest{(t >= 0.5f) ? b : a};
    out.curbLeft = nearest.curbLeft;
    out.curbRight = nearest.curbRight;
    out.barrierLeft = nearest.barrierLeft;
    out.barrierRight = nearest.barrierRight;
    out.isElevatedBridge = nearest.isElevatedBridge;
    return out;
}

TrackProjection TrackSpline::FinalizeProjection(const glm::vec3& worldPos, size_t bestIdx) const noexcept {
    const TrackSample& base{samples_[bestIdx]};
    const glm::vec3 rel{worldPos - base.pos};
    const float along{std::clamp(glm::dot(rel, base.tangent), -sampleSpacing_, sampleSpacing_)};
    const float exactS{WrapS(static_cast<float>(bestIdx) * sampleSpacing_ + along)};
    const TrackSample sample{EvaluateAtS(exactS)};
    const glm::vec3 delta{worldPos - sample.pos};
    const float d{glm::dot(delta, sample.right)};
    // Height on banked road surface at lateral offset d
    const float trackY{sample.pos.y + sample.right.y * d};
    return TrackProjection{
        .s = exactS,
        .d = d,
        .trackY = trackY,
        .sample = sample,
        .distSq = WeightedDistSq(worldPos, sample.pos),
    };
}

TrackProjection TrackSpline::ProjectPoint(const glm::vec3& worldPos, float hintS) const noexcept {
    if (samples_.empty()) {
        return TrackProjection{};
    }

    const size_t n{samples_.size()};
    size_t bestIdx{0};
    float bestDistSq{std::numeric_limits<float>::max()};

    // 1. Local search around hintS (+/- 40 m) with 4x Y weighting for overpass/figure-8 disambiguation
    if (hintS >= 0.0f && std::isfinite(hintS)) {
        const float ws{WrapS(hintS)};
        const int64_t centerIdx{static_cast<int64_t>(std::floor(ws / sampleSpacing_)) % static_cast<int64_t>(n)};
        const int64_t halfWin{std::max<int64_t>(4, static_cast<int64_t>(std::ceil(40.0f / sampleSpacing_)))};
        for (int64_t offset = -halfWin; offset <= halfWin; ++offset) {
            const size_t idx{
                static_cast<size_t>((centerIdx + offset + static_cast<int64_t>(n) * 4) % static_cast<int64_t>(n))};
            const float dSq{WeightedDistSq(worldPos, samples_[idx].pos)};
            if (dSq < bestDistSq) {
                bestDistSq = dSq;
                bestIdx = idx;
            }
        }
        if (bestDistSq <= 900.0f) {
            return FinalizeProjection(worldPos, bestIdx);
        }
    }

    // 2. O(1) 2D Spatial Grid lookup (3x3 neighborhood around point's cell)
    const int32_t cx{static_cast<int32_t>(std::floor(worldPos.x / kGridCellSizeM))};
    const int32_t cz{static_cast<int32_t>(std::floor(worldPos.z / kGridCellSizeM))};
    for (int32_t dz = -2; dz <= 2; ++dz) {
        for (int32_t dx = -2; dx <= 2; ++dx) {
            const auto it = spatialGrid_.find(PackCellKey(cx + dx, cz + dz));
            if (it == spatialGrid_.end()) {
                continue;
            }
            for (const uint32_t idx : it->second) {
                const float dSq{WeightedDistSq(worldPos, samples_[idx].pos)};
                if (dSq < bestDistSq) {
                    bestDistSq = dSq;
                    bestIdx = idx;
                }
            }
        }
    }

    // 3. Fallback full scan if far outside track grid
    if (bestDistSq == std::numeric_limits<float>::max()) {
        for (size_t i = 0; i < n; ++i) {
            const float dSq{WeightedDistSq(worldPos, samples_[i].pos)};
            if (dSq < bestDistSq) {
                bestDistSq = dSq;
                bestIdx = i;
            }
        }
    }

    return FinalizeProjection(worldPos, bestIdx);
}

int32_t TrackSpline::CheckBoostPad(float prevS, float currS, float d) const noexcept {
    if (boostPads_.empty() || totalLength_ <= 0.0f) {
        return -1;
    }
    const float ds{SignedDeltaS(prevS, currS)};
    for (size_t i = 0; i < boostPads_.size(); ++i) {
        const auto& pad = boostPads_[i];
        if (std::abs(d - pad.dCenter) > pad.halfWidth) {
            continue;
        }
        const float padLen{WrapS(pad.sEnd - pad.sStart)};
        const float relCurr{WrapS(currS - pad.sStart)};
        if (relCurr <= padLen) {
            return static_cast<int32_t>(i);
        }
        if (ds > 0.0f) {
            const float distToStart{WrapS(pad.sStart - prevS)};
            if (distToStart <= ds) {
                return static_cast<int32_t>(i);
            }
        }
    }
    return -1;
}

} // namespace racer::sim
