/**
 * @file TrackMeshBuilder.cpp
 * @brief Generates frustum-cullable track chunks with road, 3D curbs, Jersey barriers, guardrails, shoulders, and boost
 * pads.
 */
#include "render/TrackMeshBuilder.hpp"
#include "render/BiomeTerrainHeight.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace racer::render {

namespace {

struct ProfileNode {
    float lateralOffsetM{0.0f};
    float heightOffsetM{0.0f};
    float u{0.0f};
    float ao{1.0f};
};

void EmitStrip(TrackChunkGeometry& chunk, const std::vector<sim::TrackSample>& ringSamples,
               const std::vector<float>& ringS, const std::vector<ProfileNode>& profile, float surfaceId,
               float sideFlag, bool includeInShadow, bool computeHardNormals, bool closedCrossSection = false) {
    if (ringSamples.size() < 2 || profile.size() < 2) {
        return;
    }

    const size_t nRings{ringSamples.size()};
    const size_t nProf{profile.size()};

    if (!computeHardNormals) {
        const uint32_t baseVertex{static_cast<uint32_t>(chunk.vertices.size())};
        for (size_t ri{0}; ri < nRings; ++ri) {
            const auto& smp{ringSamples[ri]};
            const float sVal{ringS[ri]};
            for (size_t pi{0}; pi < nProf; ++pi) {
                const auto& pn{profile[pi]};
                const glm::vec3 pos{smp.pos + smp.right * pn.lateralOffsetM + smp.up * pn.heightOffsetM};
                chunk.bounds.Expand(pos);

                glm::vec3 nrm{smp.up};
                if (pi + 1 < nProf && pi > 0) {
                    const float dLat{profile[pi + 1].lateralOffsetM - profile[pi - 1].lateralOffsetM};
                    const float dH{profile[pi + 1].heightOffsetM - profile[pi - 1].heightOffsetM};
                    const glm::vec3 slopeVec{smp.right * dLat + smp.up * dH};
                    if (glm::length(slopeVec) > 1e-5f) {
                        nrm = glm::normalize(glm::cross(smp.tangent, slopeVec));
                        if (glm::dot(nrm, smp.up) < 0.0f) {
                            nrm = -nrm;
                        }
                    }
                }
                chunk.vertices.push_back(TrackVertex{
                    .position = pos,
                    .normal = nrm,
                    .uv = {pn.u, sVal},
                    .attrs = {surfaceId, smp.curvature, sideFlag, pn.ao},
                });
            }
        }

        for (size_t ri{0}; ri + 1 < nRings; ++ri) {
            for (size_t pi{0}; pi + 1 < nProf; ++pi) {
                const uint32_t i00{baseVertex + static_cast<uint32_t>(ri * nProf + pi)};
                const uint32_t i10{i00 + 1u};
                const uint32_t i01{i00 + static_cast<uint32_t>(nProf)};
                const uint32_t i11{i01 + 1u};

                chunk.indices.push_back(i00);
                chunk.indices.push_back(i10);
                chunk.indices.push_back(i01);
                chunk.indices.push_back(i10);
                chunk.indices.push_back(i11);
                chunk.indices.push_back(i01);

                if (includeInShadow) {
                    chunk.shadowIndices.push_back(i00);
                    chunk.shadowIndices.push_back(i10);
                    chunk.shadowIndices.push_back(i01);
                    chunk.shadowIndices.push_back(i10);
                    chunk.shadowIndices.push_back(i11);
                    chunk.shadowIndices.push_back(i01);
                }
            }
        }
        return;
    }

    // Hard-edged quads for crisp NJ concrete barriers and metal guardrails
    const size_t segCount{closedCrossSection ? nProf : (nProf - 1)};
    for (size_t ri{0}; ri + 1 < nRings; ++ri) {
        const auto& s0{ringSamples[ri]};
        const auto& s1{ringSamples[ri + 1]};
        for (size_t pi{0}; pi < segCount; ++pi) {
            const auto& pa{profile[pi]};
            const auto& pb{profile[(pi + 1) % nProf]};

            const glm::vec3 v00{s0.pos + s0.right * pa.lateralOffsetM + s0.up * pa.heightOffsetM};
            const glm::vec3 v10{s0.pos + s0.right * pb.lateralOffsetM + s0.up * pb.heightOffsetM};
            const glm::vec3 v01{s1.pos + s1.right * pa.lateralOffsetM + s1.up * pa.heightOffsetM};
            const glm::vec3 v11{s1.pos + s1.right * pb.lateralOffsetM + s1.up * pb.heightOffsetM};

            chunk.bounds.Expand(v00);
            chunk.bounds.Expand(v10);
            chunk.bounds.Expand(v01);
            chunk.bounds.Expand(v11);

            const glm::vec3 e1{v10 - v00};
            const glm::vec3 e2{v01 - v00};
            glm::vec3 nrm{glm::cross(e1, e2)};
            const float nLen{glm::length(nrm)};
            nrm = (nLen > 1e-6f) ? (nrm / nLen) : s0.up;

            const uint32_t base{static_cast<uint32_t>(chunk.vertices.size())};
            chunk.vertices.push_back({v00, nrm, {pa.u, ringS[ri]}, {surfaceId, s0.curvature, sideFlag, pa.ao}});
            chunk.vertices.push_back({v10, nrm, {pb.u, ringS[ri]}, {surfaceId, s0.curvature, sideFlag, pb.ao}});
            chunk.vertices.push_back({v01, nrm, {pa.u, ringS[ri + 1]}, {surfaceId, s1.curvature, sideFlag, pa.ao}});
            chunk.vertices.push_back({v11, nrm, {pb.u, ringS[ri + 1]}, {surfaceId, s1.curvature, sideFlag, pb.ao}});

            chunk.indices.push_back(base + 0u);
            chunk.indices.push_back(base + 1u);
            chunk.indices.push_back(base + 2u);
            chunk.indices.push_back(base + 1u);
            chunk.indices.push_back(base + 3u);
            chunk.indices.push_back(base + 2u);

            if (includeInShadow) {
                chunk.shadowIndices.push_back(base + 0u);
                chunk.shadowIndices.push_back(base + 1u);
                chunk.shadowIndices.push_back(base + 2u);
                chunk.shadowIndices.push_back(base + 1u);
                chunk.shadowIndices.push_back(base + 3u);
                chunk.shadowIndices.push_back(base + 2u);
            }
        }
    }
}

void EmitBarrierSide(TrackChunkGeometry& chunk, const std::vector<sim::TrackSample>& samples,
                     const std::vector<float>& ringS, bool isRightSide, sim::BarrierType type) {
    if (type == sim::BarrierType::None) {
        return;
    }
    const float sign{isRightSide ? 1.0f : -1.0f};
    std::vector<sim::TrackSample> tmpSamples = samples;

    if (type == sim::BarrierType::ConcreteCyanWhite || type == sim::BarrierType::ConcreteWithRail) {
        // High-poly 7-point chamfered NJ Concrete Barrier profile: 0.44 m base, 0.92 m tall,
        // angled toe + beveled top shoulders for crisp comic-PBR rim highlights
        std::vector<ProfileNode> unitProf{
            {0.0f, -0.04f, 0.0f, 0.72f},
            {0.08f * sign, 0.22f, 0.18f, 0.86f},
            {0.13f * sign, 0.86f, 0.44f, 0.98f},
            {0.17f * sign, 0.92f, 0.56f, 1.0f},
            {0.31f * sign, 0.92f, 0.72f, 1.0f},
            {0.35f * sign, 0.86f, 0.82f, 0.96f},
            {0.44f * sign, -0.04f, 1.0f, 0.78f},
        };
        if (!isRightSide) {
            std::reverse(unitProf.begin(), unitProf.end());
        }

        // Shift sample positions laterally to inner barrier edge (halfW + 0.15 m)
        for (auto& s : tmpSamples) {
            const float offset{(s.width * 0.5f + 0.15f) * sign};
            s.pos += s.right * offset;
        }
        EmitStrip(chunk, tmpSamples, ringS, unitProf, 2.0f, sign, true, true, false);
    }

    if (type == sim::BarrierType::MetalGuardrail || type == sim::BarrierType::ConcreteWithRail) {
        const float baseOff{(type == sim::BarrierType::ConcreteWithRail) ? 0.36f : 0.20f};
        const float baseY{(type == sim::BarrierType::ConcreteWithRail) ? 0.92f : 0.35f};
        // 6-point W-beam Armco guardrail profile (two corrugation crests + central valley)
        std::vector<ProfileNode> railProf{
            {0.0f, baseY, 0.00f, 0.78f},
            {0.09f * sign, baseY + 0.06f, 0.22f, 0.96f},
            {0.02f * sign, baseY + 0.17f, 0.50f, 0.76f},
            {0.09f * sign, baseY + 0.28f, 0.78f, 0.98f},
            {0.0f, baseY + 0.34f, 0.92f, 0.85f},
            {0.0f, baseY, 1.00f, 0.72f},
        };
        if (!isRightSide) {
            std::reverse(railProf.begin(), railProf.end());
        }
        std::vector<sim::TrackSample> railSamples = samples;
        for (auto& s : railSamples) {
            s.pos += s.right * ((s.width * 0.5f + baseOff) * sign);
        }
        EmitStrip(chunk, railSamples, ringS, railProf, 3.0f, sign, true, true, false);
    }
}

} // namespace

std::vector<TrackChunkGeometry> TrackMeshBuilder::Build(const sim::TrackSpline& track,
                                                        const std::vector<sim::BoostPadDef>& boostPads) {
    std::vector<TrackChunkGeometry> chunks{};
    if (!track.IsBuilt()) {
        return chunks;
    }

    const float totalLen{track.GetTotalLength()};
    const int numChunks{std::max(1, static_cast<int>(std::ceil(totalLen / kChunkLengthM)))};
    const float chunkLen{totalLen / static_cast<float>(numChunks)};
    constexpr float kStepM{1.0f};

    chunks.reserve(static_cast<size_t>(numChunks));

    for (int ci{0}; ci < numChunks; ++ci) {
        const float sStart{static_cast<float>(ci) * chunkLen};
        const float sEnd{static_cast<float>(ci + 1) * chunkLen};
        const int steps{std::max(4, static_cast<int>(std::ceil((sEnd - sStart) / kStepM)))};

        std::vector<sim::TrackSample> ringSamples{};
        std::vector<float> ringS{};
        ringSamples.reserve(static_cast<size_t>(steps + 1));
        ringS.reserve(static_cast<size_t>(steps + 1));

        for (int si{0}; si <= steps; ++si) {
            const float t{static_cast<float>(si) / static_cast<float>(steps)};
            const float sVal{sStart + t * (sEnd - sStart)};
            ringSamples.push_back(track.EvaluateAtS(track.WrapS(sVal)));
            ringS.push_back(sVal);
        }

        TrackChunkGeometry chunk{};

        // 1. Main asphalt deck (10 lateral subdivisions across width for smooth banking & curvature)
        // Build via custom vertex rows because width(s) varies slightly per sample
        {
            constexpr int kRoadCols{10};
            const uint32_t baseVertex{static_cast<uint32_t>(chunk.vertices.size())};
            for (size_t ri{0}; ri < ringSamples.size(); ++ri) {
                const auto& smp{ringSamples[ri]};
                const float halfW{smp.width * 0.5f};
                for (int c{0}; c <= kRoadCols; ++c) {
                    const float u{static_cast<float>(c) / static_cast<float>(kRoadCols)};
                    const float lat{(u * 2.0f - 1.0f) * halfW};
                    const float edgeAo{(c == 0 || c == kRoadCols) ? 0.88f : 1.0f};
                    const glm::vec3 pos{smp.pos + smp.right * lat};
                    chunk.bounds.Expand(pos);
                    chunk.vertices.push_back(TrackVertex{
                        .position = pos,
                        .normal = smp.up,
                        .uv = {u, ringS[ri]},
                        .attrs = {0.0f, smp.curvature, 0.0f, edgeAo},
                    });
                }
            }
            const size_t stride{kRoadCols + 1};
            for (size_t ri{0}; ri + 1 < ringSamples.size(); ++ri) {
                const bool bridgeShadow{ringSamples[ri].isElevatedBridge || ringSamples[ri + 1].isElevatedBridge};
                for (int c{0}; c < kRoadCols; ++c) {
                    const uint32_t i00{baseVertex + static_cast<uint32_t>(ri * stride + static_cast<size_t>(c))};
                    const uint32_t i10{i00 + 1u};
                    const uint32_t i01{i00 + static_cast<uint32_t>(stride)};
                    const uint32_t i11{i01 + 1u};
                    chunk.indices.push_back(i00);
                    chunk.indices.push_back(i10);
                    chunk.indices.push_back(i01);
                    chunk.indices.push_back(i10);
                    chunk.indices.push_back(i11);
                    chunk.indices.push_back(i01);
                    if (bridgeShadow) {
                        chunk.shadowIndices.push_back(i00);
                        chunk.shadowIndices.push_back(i10);
                        chunk.shadowIndices.push_back(i01);
                        chunk.shadowIndices.push_back(i10);
                        chunk.shadowIndices.push_back(i11);
                        chunk.shadowIndices.push_back(i01);
                    }
                }
            }
        }

        // 2. Shoulder / Promenade strips outside barriers (surfaceId = 4)
        for (int side : {-1, 1}) {
            const float sign{static_cast<float>(side)};
            const uint32_t baseVertex{static_cast<uint32_t>(chunk.vertices.size())};
            for (size_t ri{0}; ri < ringSamples.size(); ++ri) {
                const auto& smp{ringSamples[ri]};
                const float innerLat{(smp.width * 0.5f + 0.50f) * sign};
                const float outerLat{(smp.width * 0.5f + 2.10f) * sign};
                const glm::vec3 pIn{smp.pos + smp.right * innerLat - smp.up * 0.04f};
                const glm::vec3 pOut{smp.pos + smp.right * outerLat - smp.up * 0.14f};
                chunk.bounds.Expand(pIn);
                chunk.bounds.Expand(pOut);
                if (side > 0) {
                    chunk.vertices.push_back({pIn, smp.up, {0.0f, ringS[ri]}, {4.0f, smp.curvature, sign, 0.85f}});
                    chunk.vertices.push_back({pOut, smp.up, {1.0f, ringS[ri]}, {4.0f, smp.curvature, sign, 0.95f}});
                } else {
                    chunk.vertices.push_back({pOut, smp.up, {1.0f, ringS[ri]}, {4.0f, smp.curvature, sign, 0.95f}});
                    chunk.vertices.push_back({pIn, smp.up, {0.0f, ringS[ri]}, {4.0f, smp.curvature, sign, 0.85f}});
                }
            }
            for (size_t ri{0}; ri + 1 < ringSamples.size(); ++ri) {
                const uint32_t i00{baseVertex + static_cast<uint32_t>(ri * 2u)};
                const uint32_t i10{i00 + 1u};
                const uint32_t i01{i00 + 2u};
                const uint32_t i11{i01 + 1u};
                chunk.indices.push_back(i00);
                chunk.indices.push_back(i10);
                chunk.indices.push_back(i01);
                chunk.indices.push_back(i10);
                chunk.indices.push_back(i11);
                chunk.indices.push_back(i01);
            }
        }

        // 3. 3D Curbs (surfaceId = 1), emitted per contiguous segment where curbLeft/curbRight is true
        auto emitCurbs = [&](bool rightSide) {
            const float sign{rightSide ? 1.0f : -1.0f};
            size_t segStart{0};
            while (segStart + 1 < ringSamples.size()) {
                const bool active0{rightSide ? ringSamples[segStart].curbRight : ringSamples[segStart].curbLeft};
                if (!active0) {
                    ++segStart;
                    continue;
                }
                size_t segEnd{segStart + 1};
                while (segEnd < ringSamples.size() &&
                       (rightSide ? ringSamples[segEnd].curbRight : ringSamples[segEnd].curbLeft)) {
                    ++segEnd;
                }
                const uint32_t baseVertex{static_cast<uint32_t>(chunk.vertices.size())};
                // 5-point rounded 3D curb profile for smooth comic-PBR highlights
                static constexpr std::array<std::array<float, 4>, 5> kCurbPts{{
                    {-0.68f, 0.004f, 0.00f, 0.88f},
                    {-0.48f, 0.046f, 0.28f, 0.96f},
                    {-0.22f, 0.068f, 0.54f, 1.00f},
                    {-0.02f, 0.052f, 0.78f, 0.94f},
                    {0.16f, 0.002f, 1.00f, 0.82f},
                }};
                for (size_t ri{segStart}; ri < segEnd; ++ri) {
                    const auto& smp{ringSamples[ri]};
                    const float edge{smp.width * 0.5f};
                    for (size_t pi{0}; pi < kCurbPts.size(); ++pi) {
                        const size_t idx{rightSide ? pi : (kCurbPts.size() - 1u - pi)};
                        const auto& cp{kCurbPts[idx]};
                        const glm::vec3 p{smp.pos + smp.right * ((edge + cp[0]) * sign) + smp.up * cp[1]};
                        chunk.bounds.Expand(p);
                        // Compute smooth rounded normal along curb cross-section
                        const size_t idxPrev{(idx > 0u) ? (idx - 1u) : 0u};
                        const size_t idxNext{(idx + 1u < kCurbPts.size()) ? (idx + 1u) : (kCurbPts.size() - 1u)};
                        const float dLat{(kCurbPts[idxNext][0] - kCurbPts[idxPrev][0]) * sign};
                        const float dH{kCurbPts[idxNext][1] - kCurbPts[idxPrev][1]};
                        const glm::vec3 slopeVec{smp.right * dLat + smp.up * dH};
                        glm::vec3 nrm{smp.up};
                        if (glm::length(slopeVec) > 1e-5f) {
                            nrm = glm::normalize(glm::cross(smp.tangent, slopeVec));
                            if (glm::dot(nrm, smp.up) < 0.0f) {
                                nrm = -nrm;
                            }
                        }
                        chunk.vertices.push_back(
                            {p, nrm, {cp[2], ringS[ri]}, {1.0f, smp.curvature, sign, cp[3]}});
                    }
                }
                const size_t nRows{segEnd - segStart};
                constexpr uint32_t kCurbStride{5u};
                for (size_t ri{0}; ri + 1 < nRows; ++ri) {
                    for (uint32_t c{0}; c < kCurbStride - 1u; ++c) {
                        const uint32_t i00{baseVertex + static_cast<uint32_t>(ri * kCurbStride + c)};
                        const uint32_t i10{i00 + 1u};
                        const uint32_t i01{i00 + kCurbStride};
                        const uint32_t i11{i01 + 1u};
                        chunk.indices.push_back(i00);
                        chunk.indices.push_back(i10);
                        chunk.indices.push_back(i01);
                        chunk.indices.push_back(i10);
                        chunk.indices.push_back(i11);
                        chunk.indices.push_back(i01);
                    }
                }
                segStart = segEnd;
            }
        };
        emitCurbs(false);
        emitCurbs(true);

        // 4. Barriers (surfaceId = 2 ConcreteCyanWhite, surfaceId = 3 MetalGuardrail)
        const sim::BarrierType leftB{ringSamples[ringSamples.size() / 2].barrierLeft};
        const sim::BarrierType rightB{ringSamples[ringSamples.size() / 2].barrierRight};
        EmitBarrierSide(chunk, ringSamples, ringS, false, leftB);
        EmitBarrierSide(chunk, ringSamples, ringS, true, rightB);

        // 4b. Elevated Viaduct deck underside & concrete support piers every 32 m down to terrain/seabed
        for (size_t ri{0}; ri + 1 < ringSamples.size(); ++ri) {
            if (!ringSamples[ri].isElevatedBridge) {
                continue;
            }
            const auto& s0{ringSamples[ri]};
            const auto& s1{ringSamples[ri + 1]};
            const float hw0{s0.width * 0.5f + 0.55f};
            const float hw1{s1.width * 0.5f + 0.55f};
            const glm::vec3 bl0{s0.pos - s0.right * hw0 - s0.up * 1.15f};
            const glm::vec3 br0{s0.pos + s0.right * hw0 - s0.up * 1.15f};
            const glm::vec3 bl1{s1.pos - s1.right * hw1 - s1.up * 1.15f};
            const glm::vec3 br1{s1.pos + s1.right * hw1 - s1.up * 1.15f};
            const uint32_t vb{static_cast<uint32_t>(chunk.vertices.size())};
            chunk.vertices.push_back({bl0, -s0.up, {0.0f, ringS[ri]}, {2.0f, 0.0f, 0.0f, 0.65f}});
            chunk.vertices.push_back({br0, -s0.up, {1.0f, ringS[ri]}, {2.0f, 0.0f, 0.0f, 0.65f}});
            chunk.vertices.push_back({bl1, -s1.up, {0.0f, ringS[ri + 1]}, {2.0f, 0.0f, 0.0f, 0.65f}});
            chunk.vertices.push_back({br1, -s1.up, {1.0f, ringS[ri + 1]}, {2.0f, 0.0f, 0.0f, 0.65f}});
            chunk.indices.insert(chunk.indices.end(), {vb, vb + 2u, vb + 1u, vb + 1u, vb + 2u, vb + 3u});
            chunk.shadowIndices.insert(chunk.shadowIndices.end(), {vb, vb + 2u, vb + 1u, vb + 1u, vb + 2u, vb + 3u});
            chunk.bounds.Expand(bl0);
            chunk.bounds.Expand(br0);
            if (static_cast<int>(std::floor(ringS[ri])) % 32 == 0) {
                for (float latFrac : {-0.34f, 0.34f}) {
                    const glm::vec3 topCtr{s0.pos + s0.right * (s0.width * latFrac) - s0.up * 1.10f};
                    const float groundY{EvaluateBiomeTerrainHeight(topCtr.x, topCtr.z, track, "city") - 2.0f};
                    if (topCtr.y <= groundY + 0.5f) continue;
                    const glm::vec3 botCtr{topCtr.x, groundY, topCtr.z};
                    constexpr float kPr{1.15f};
                    const std::array<glm::vec3, 4> corners{
                        glm::vec3{-kPr, 0.0f, -kPr}, glm::vec3{kPr, 0.0f, -kPr},
                        glm::vec3{kPr, 0.0f, kPr}, glm::vec3{-kPr, 0.0f, kPr}};
                    for (size_t k{0}; k < 4u; ++k) {
                        const glm::vec3 cA{corners[k]};
                        const glm::vec3 cB{corners[(k + 1u) % 4u]};
                        const glm::vec3 p0{botCtr + cA};
                        const glm::vec3 p1{botCtr + cB};
                        const glm::vec3 p2{topCtr + cA};
                        const glm::vec3 p3{topCtr + cB};
                        const glm::vec3 n{glm::normalize(glm::cross(p1 - p0, p2 - p0))};
                        const uint32_t pb{static_cast<uint32_t>(chunk.vertices.size())};
                        chunk.vertices.push_back({p0, n, {0.0f, 0.0f}, {2.0f, 0.0f, 0.0f, 0.72f}});
                        chunk.vertices.push_back({p1, n, {1.0f, 0.0f}, {2.0f, 0.0f, 0.0f, 0.72f}});
                        chunk.vertices.push_back({p2, n, {0.0f, 1.0f}, {2.0f, 0.0f, 0.0f, 0.85f}});
                        chunk.vertices.push_back({p3, n, {1.0f, 1.0f}, {2.0f, 0.0f, 0.0f, 0.85f}});
                        chunk.indices.insert(chunk.indices.end(), {pb, pb + 1u, pb + 2u, pb + 1u, pb + 3u, pb + 2u});
                        chunk.shadowIndices.insert(chunk.shadowIndices.end(),
                                                   {pb, pb + 1u, pb + 2u, pb + 1u, pb + 3u, pb + 2u});
                        chunk.bounds.Expand(p0);
                    }
                }
            }
        }

        // 4c. Chamfered Tunnel Vault (6.2 m height) when isTunnel == true
        {
            size_t tStart{0};
            while (tStart + 1 < ringSamples.size()) {
                if (!ringSamples[tStart].isTunnel) {
                    ++tStart;
                    continue;
                }
                size_t tEnd{tStart + 1};
                while (tEnd < ringSamples.size() && ringSamples[tEnd].isTunnel) {
                    ++tEnd;
                }
                std::vector<sim::TrackSample> tSamples(ringSamples.begin() + static_cast<ptrdiff_t>(tStart),
                                                       ringSamples.begin() + static_cast<ptrdiff_t>(tEnd));
                std::vector<float> tRingS(ringS.begin() + static_cast<ptrdiff_t>(tStart),
                                          ringS.begin() + static_cast<ptrdiff_t>(tEnd));
                const float hw{tSamples[0].width * 0.5f + 0.65f};
                std::vector<ProfileNode> archProf{
                    {-hw, 0.0f, 0.0f, 0.55f},
                    {-hw, 3.8f, 0.25f, 0.65f},
                    {-hw * 0.72f, 5.8f, 0.42f, 0.75f},
                    {0.0f, 6.2f, 0.50f, 0.82f},
                    {hw * 0.72f, 5.8f, 0.58f, 0.75f},
                    {hw, 3.8f, 0.75f, 0.65f},
                    {hw, 0.0f, 1.0f, 0.55f},
                };
                EmitStrip(chunk, tSamples, tRingS, archProf, 2.0f, 0.0f, true, true, false);
                tStart = tEnd;
            }
        }

        // 5. Boost pads overlapping this chunk (surfaceId = 5)
        for (const auto& pad : boostPads) {
            if (pad.sEnd < sStart || pad.sStart > sEnd) {
                continue;
            }
            const float ps0{std::max(sStart, pad.sStart)};
            const float ps1{std::min(sEnd, pad.sEnd)};
            if (ps1 - ps0 < 0.25f) {
                continue;
            }
            const int pSteps{std::max(2, static_cast<int>(std::ceil((ps1 - ps0) / 2.0f)))};
            const uint32_t baseVertex{static_cast<uint32_t>(chunk.vertices.size())};
            for (int pi{0}; pi <= pSteps; ++pi) {
                const float frac{static_cast<float>(pi) / static_cast<float>(pSteps)};
                const float sVal{ps0 + frac * (ps1 - ps0)};
                const auto smp{track.EvaluateAtS(track.WrapS(sVal))};
                const glm::vec3 pL{smp.pos + smp.right * (pad.dCenter - pad.halfWidth) + smp.up * 0.022f};
                const glm::vec3 pR{smp.pos + smp.right * (pad.dCenter + pad.halfWidth) + smp.up * 0.022f};
                chunk.bounds.Expand(pL);
                chunk.bounds.Expand(pR);
                const float padV{(sVal - pad.sStart) / std::max(0.5f, pad.sEnd - pad.sStart)};
                chunk.vertices.push_back({pL, smp.up, {0.0f, padV}, {5.0f, 0.0f, 0.0f, 1.0f}});
                chunk.vertices.push_back({pR, smp.up, {1.0f, padV}, {5.0f, 0.0f, 0.0f, 1.0f}});
            }
            for (int pi{0}; pi < pSteps; ++pi) {
                const uint32_t i00{baseVertex + static_cast<uint32_t>(pi * 2)};
                const uint32_t i10{i00 + 1u};
                const uint32_t i01{i00 + 2u};
                const uint32_t i11{i01 + 1u};
                chunk.indices.push_back(i00);
                chunk.indices.push_back(i10);
                chunk.indices.push_back(i01);
                chunk.indices.push_back(i10);
                chunk.indices.push_back(i11);
                chunk.indices.push_back(i01);
            }
        }

        if (!chunk.indices.empty()) {
            chunks.push_back(std::move(chunk));
        }
    }

    return chunks;
}

} // namespace racer::render
