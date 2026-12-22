/**
 * @file TerrainWorld.cpp
 * @brief Implementation of valley terrain generation (hills, terraced quarry, creek, pond), sculpting, and save/load.
 */
#include "sim/TerrainWorld.hpp"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace medieval::sim {

namespace {

float SmoothStep(float e0, float e1, float x) noexcept {
    const float t{std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f)};
    return t * t * (3.0f - 2.0f * t);
}

float Hash2D(int x, int z, uint32_t seed) noexcept {
    uint32_t h{static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(z) * 668265263u + seed * 1442695041u};
    h = (h ^ (h >> 13u)) * 1274126177u;
    h ^= (h >> 16u);
    return static_cast<float>(h & 0xFFFFu) / 65535.0f;
}

float ValueNoise(float x, float z, uint32_t seed) noexcept {
    const int ix{static_cast<int>(std::floor(x))};
    const int iz{static_cast<int>(std::floor(z))};
    const float fx{x - static_cast<float>(ix)};
    const float fz{z - static_cast<float>(iz)};
    const float ux{fx * fx * (3.0f - 2.0f * fx)};
    const float uz{fz * fz * (3.0f - 2.0f * fz)};

    const float v00{Hash2D(ix, iz, seed)};
    const float v10{Hash2D(ix + 1, iz, seed)};
    const float v01{Hash2D(ix, iz + 1, seed)};
    const float v11{Hash2D(ix + 1, iz + 1, seed)};
    return std::lerp(std::lerp(v00, v10, ux), std::lerp(v01, v11, ux), uz);
}

float Fbm2D(float x, float z, uint32_t seed) noexcept {
    float sum{0.0f};
    float amp{0.55f};
    float freq{1.0f};
    for (int i{0}; i < 3; ++i) {
        sum += (ValueNoise(x * freq, z * freq, seed + static_cast<uint32_t>(i * 31)) - 0.5f) * 2.0f * amp;
        freq *= 2.1f;
        amp *= 0.48f;
    }
    return sum;
}

} // namespace

float RiverCenterZ(float x) noexcept {
    return 18.0f + 8.0f * std::sin(x * 0.045f);
}

float TributaryCenterZ(float x) noexcept {
    const float t{std::clamp((x + 64.0f) / 36.0f, 0.0f, 1.0f)};
    return std::lerp(-14.0f, 6.5f, t) + 2.4f * std::sin(t * 3.14159f);
}

float ComputeValleyHeight(float x, float z, uint32_t seed) noexcept {
    // 1. Flat central village plateau (r <= 32 m, keeping (0,0), (-10,-10) and (28,10) level),
    //    rising gently into enclosing forested hills
    const float r{std::hypot(x, z)};
    const float hillMask{SmoothStep(32.0f, 68.0f, r)};
    const float outerR{std::max(0.0f, r - 52.0f)};
    const float fbm{Fbm2D(x * 0.022f, z * 0.022f, seed)};
    const float hills{hillMask * (2.6f * fbm + 0.0024f * outerR * outerR)};

    // 2. Terraced northwest quarry plateau (X in [-78, -32], Z in [-68, -22])
    const float qx{SmoothStep(-30.0f, -48.0f, x) * (1.0f - SmoothStep(-76.0f, -92.0f, x))};
    const float qz{SmoothStep(-20.0f, -38.0f, z) * (1.0f - SmoothStep(-66.0f, -82.0f, z))};
    const float rawQuarry{9.0f * qx * qz};
    const float quarryStep{std::lerp(rawQuarry, std::round(rawQuarry / 2.2f) * 2.2f, 0.55f)};

    // 2b. Gentle northeast orchard terrace (X in [36, 84], Z in [-62, -16]) rising to +4.2 m
    const float nx{SmoothStep(34.0f, 50.0f, x) * (1.0f - SmoothStep(78.0f, 94.0f, x))};
    const float nz{SmoothStep(-14.0f, -28.0f, z) * (1.0f - SmoothStep(-58.0f, -74.0f, z))};
    const float neTerrace{4.2f * nx * nz};

    // 2c. Southern wooded ridge beyond the creek (Z > 40 m)
    const float southRidge{3.8f * SmoothStep(38.0f, 72.0f, z)};

    // 3. Winding creek (Z ~= 18 m, bridge at X=0)
    const float distRiver{std::abs(z - RiverCenterZ(x))};
    const float riverCarve{-1.70f * (1.0f - SmoothStep(2.3f, 6.2f, distRiver))};

    // 4. Village millpond in the western meadow (-28, 8)
    const float distPond{std::hypot((x + 28.0f) * 0.85f, z - 8.0f)};
    const float pondCarve{-1.65f * (1.0f - SmoothStep(4.0f, 8.0f, distPond))};

    // 5. NW mountain stream feeding down into the millpond (X in [-64, -27])
    float streamCarve{0.0f};
    if (x >= -65.0f && x <= -26.0f) {
        const float endFade{SmoothStep(-65.0f, -61.0f, x) * (1.0f - SmoothStep(-30.0f, -26.0f, x))};
        const float distStream{std::abs(z - TributaryCenterZ(x))};
        streamCarve = -0.95f * endFade * (1.0f - SmoothStep(1.0f, 2.8f, distStream));
    }

    return hills + quarryStep + neTerrace + southRidge + std::min({riverCarve, pondCarve, streamCarve});
}

TerrainWorld::TerrainWorld() {
    Initialize();
}

void TerrainWorld::Initialize(uint32_t seed) {
    seed_ = seed;
    heights_.resize(static_cast<size_t>(kGridDim) * kGridDim);
    for (int gz{0}; gz < kGridDim; ++gz) {
        const float wz{static_cast<float>(gz - kHalfSizeMeters)};
        for (int gx{0}; gx < kGridDim; ++gx) {
            const float wx{static_cast<float>(gx - kHalfSizeMeters)};
            heights_[static_cast<size_t>(gz) * kGridDim + static_cast<size_t>(gx)] = ComputeValleyHeight(wx, wz, seed_);
        }
    }

    RecomputeChunkBounds();

    splatmapRgba_.resize(static_cast<size_t>(kSplatDim) * kSplatDim * 4u);
    for (int gz{0}; gz < kSplatDim; ++gz) {
        const float wz{static_cast<float>(gz - kHalfSizeMeters) + 0.5f};
        for (int gx{0}; gx < kSplatDim; ++gx) {
            const float wx{static_cast<float>(gx - kHalfSizeMeters) + 0.5f};
            const float h{HeightAt(wx, wz)};
            const glm::vec3 n{NormalAt(wx, wz)};
            const float distRiver{std::abs(wz - RiverCenterZ(wx))};
            const float distPond{std::hypot((wx + 28.0f) * 0.85f, wz - 8.0f)};

            uint8_t r{235};
            uint8_t g{20};
            uint8_t b{0};
            uint8_t a{0};

            if (n.y < 0.84f) {
                const float rockW{std::clamp((0.86f - n.y) * 5.5f, 0.0f, 1.0f)};
                a = static_cast<uint8_t>(255.0f * rockW);
                r = static_cast<uint8_t>(255.0f * (1.0f - rockW));
                g = 0;
            } else if (distRiver < 4.5f || distPond < 6.5f || h < -0.50f) {
                const float dMin{std::min(distRiver, distPond * 0.7f)};
                const float shoreW{std::clamp(1.0f - (dMin - 1.8f) / 3.0f, 0.0f, 1.0f)};
                a = static_cast<uint8_t>(140.0f * shoreW);
                g = static_cast<uint8_t>(115.0f * shoreW);
                r = static_cast<uint8_t>(255 - std::min(255, int(a) + int(g)));
            }

            const size_t idx{(static_cast<size_t>(gz) * kSplatDim + static_cast<size_t>(gx)) * 4u};
            splatmapRgba_[idx + 0] = r;
            splatmapRgba_[idx + 1] = g;
            splatmapRgba_[idx + 2] = b;
            splatmapRgba_[idx + 3] = a;
        }
    }

    contactAoR8_.assign(static_cast<size_t>(kHiResSplatDim) * kHiResSplatDim, uint8_t{255});
    hiResSplatRgba_.resize(static_cast<size_t>(kHiResSplatDim) * kHiResSplatDim * 4u);
    desireHeat_.assign(static_cast<size_t>(kSplatDim) * kSplatDim, 0.0f);

    // Cobblestone plaza in village center
    PaintRect(123, 121, 134, 131, 15, 45, 195, 0);
    RebuildHiResFromCoarse();
    splatmapDirty_ = true;
    aoDirty_ = true;
    heightDirty_ = true;
    dirtyChunkMask_ = 0xFFFFu;
}

void TerrainWorld::RecomputeChunkBounds() {
    for (int cz{0}; cz < kChunksPerAxis; ++cz) {
        for (int cx{0}; cx < kChunksPerAxis; ++cx) {
            float minY{1e9f};
            float maxY{-1e9f};
            const int startX{cx * kChunkQuads};
            const int startZ{cz * kChunkQuads};
            for (int lz{0}; lz <= kChunkQuads; ++lz) {
                for (int lx{0}; lx <= kChunkQuads; ++lx) {
                    const float h{
                        heights_[static_cast<size_t>(startZ + lz) * kGridDim + static_cast<size_t>(startX + lx)]};
                    minY = std::min(minY, h);
                    maxY = std::max(maxY, h);
                }
            }
            const float minX{static_cast<float>(startX - kHalfSizeMeters)};
            const float minZ{static_cast<float>(startZ - kHalfSizeMeters)};
            chunkBounds_[static_cast<size_t>(cz) * kChunksPerAxis + static_cast<size_t>(cx)] = bgl::core::AABB{
                .minBound = {minX, minY - 0.5f, minZ},
                .maxBound = {minX + static_cast<float>(kChunkQuads), maxY + 0.5f,
                             minZ + static_cast<float>(kChunkQuads)},
            };
        }
    }
}

void TerrainWorld::UpdateRockSplatAround(int gx, int gz, int radiusCells) {
    const int rad{radiusCells + 2};
    for (int dz{-rad}; dz <= rad; ++dz) {
        const int pz{gz + dz};
        if (pz < 0 || pz >= kSplatDim)
            continue;
        for (int dx{-rad}; dx <= rad; ++dx) {
            const int px{gx + dx};
            if (px < 0 || px >= kSplatDim)
                continue;
            const float wx{static_cast<float>(px - kHalfSizeMeters) + 0.5f};
            const float wz{static_cast<float>(pz - kHalfSizeMeters) + 0.5f};
            const glm::vec3 n{NormalAt(wx, wz)};
            if (n.y < 0.84f) {
                const size_t idx{(static_cast<size_t>(pz) * kSplatDim + static_cast<size_t>(px)) * 4u};
                const uint8_t rock{static_cast<uint8_t>(std::clamp((0.86f - n.y) * 5.5f, 0.0f, 1.0f) * 255.0f)};
                splatmapRgba_[idx + 3] = std::max(splatmapRgba_[idx + 3], rock);
                splatmapRgba_[idx + 0] = static_cast<uint8_t>(255 - splatmapRgba_[idx + 3]);
            }
        }
    }
    splatmapDirty_ = true;
}

void TerrainWorld::SculptHeight(int gx, int gz, int radiusCells, float deltaMeters) {
    const int rad{std::max(1, radiusCells)};
    for (int dz{-rad}; dz <= rad; ++dz) {
        const int pz{gz + dz};
        if (pz < 0 || pz >= kGridDim)
            continue;
        for (int dx{-rad}; dx <= rad; ++dx) {
            const int px{gx + dx};
            if (px < 0 || px >= kGridDim)
                continue;
            const float dist{std::hypot(static_cast<float>(dx), static_cast<float>(dz))};
            if (dist > static_cast<float>(rad))
                continue;
            const float w{1.0f - SmoothStep(0.0f, static_cast<float>(rad), dist)};
            auto& h{heights_[static_cast<size_t>(pz) * kGridDim + static_cast<size_t>(px)]};
            h = std::clamp(h + deltaMeters * w, -4.0f, 24.0f);
        }
    }
    RecomputeChunkBounds();
    MarkChunkDirtyForGrid(gx, gz, rad + 1);
    UpdateRockSplatAround(gx, gz, rad);
    heightDirty_ = true;
}

void TerrainWorld::FlattenHeight(int gx, int gz, int radiusCells) {
    const int cx{std::clamp(gx, 0, kGridDim - 1)};
    const int cz{std::clamp(gz, 0, kGridDim - 1)};
    const float targetH{heights_[static_cast<size_t>(cz) * kGridDim + static_cast<size_t>(cx)]};
    const int rad{std::max(1, radiusCells)};
    for (int dz{-rad}; dz <= rad; ++dz) {
        const int pz{cz + dz};
        if (pz < 0 || pz >= kGridDim)
            continue;
        for (int dx{-rad}; dx <= rad; ++dx) {
            const int px{cx + dx};
            if (px < 0 || px >= kGridDim)
                continue;
            const float dist{std::hypot(static_cast<float>(dx), static_cast<float>(dz))};
            if (dist > static_cast<float>(rad))
                continue;
            const float w{1.0f - SmoothStep(0.0f, static_cast<float>(rad), dist)};
            auto& h{heights_[static_cast<size_t>(pz) * kGridDim + static_cast<size_t>(px)]};
            h = std::lerp(h, targetH, w * 0.65f);
        }
    }
    RecomputeChunkBounds();
    MarkChunkDirtyForGrid(cx, cz, rad + 1);
    heightDirty_ = true;
}

void TerrainWorld::FlattenFootprint(int centerGx, int centerGz, int halfX, int halfZ) {
    const int cx{std::clamp(centerGx, 0, kGridDim - 1)};
    const int cz{std::clamp(centerGz, 0, kGridDim - 1)};
    const float targetH{heights_[static_cast<size_t>(cz) * kGridDim + static_cast<size_t>(cx)]};
    const int rx{std::max(1, halfX)};
    const int rz{std::max(1, halfZ)};
    for (int dz{-rz - 1}; dz <= rz + 1; ++dz) {
        const int pz{cz + dz};
        if (pz < 0 || pz >= kGridDim)
            continue;
        for (int dx{-rx - 1}; dx <= rx + 1; ++dx) {
            const int px{cx + dx};
            if (px < 0 || px >= kGridDim)
                continue;
            const float nx{static_cast<float>(std::abs(dx)) / static_cast<float>(rx + 1)};
            const float nz{static_cast<float>(std::abs(dz)) / static_cast<float>(rz + 1)};
            const float edge{std::max(nx, nz)};
            const float blend{1.0f - SmoothStep(0.60f, 1.05f, edge)};
            auto& h{heights_[static_cast<size_t>(pz) * kGridDim + static_cast<size_t>(px)]};
            h = std::lerp(h, targetH, blend);
        }
    }
    RecomputeChunkBounds();
    MarkChunkDirtyForGrid(cx, cz, std::max(rx, rz) + 2);
    heightDirty_ = true;
}

void TerrainWorld::MarkChunkDirtyForGrid(int gx, int gz, int radiusCells) noexcept {
    const int minCx{std::clamp((gx - radiusCells) / kChunkQuads, 0, kChunksPerAxis - 1)};
    const int maxCx{std::clamp((gx + radiusCells) / kChunkQuads, 0, kChunksPerAxis - 1)};
    const int minCz{std::clamp((gz - radiusCells) / kChunkQuads, 0, kChunksPerAxis - 1)};
    const int maxCz{std::clamp((gz + radiusCells) / kChunkQuads, 0, kChunksPerAxis - 1)};
    for (int cz{minCz}; cz <= maxCz; ++cz) {
        for (int cx{minCx}; cx <= maxCx; ++cx) {
            dirtyChunkMask_ |= static_cast<uint16_t>(1u << (cz * kChunksPerAxis + cx));
        }
    }
}

void TerrainWorld::CarveRoadRamp(int gx0, int gz0, int gx1, int gz1, float halfWidth) {
    const int c0x{std::clamp(gx0, 0, kGridDim - 1)};
    const int c0z{std::clamp(gz0, 0, kGridDim - 1)};
    const int c1x{std::clamp(gx1, 0, kGridDim - 1)};
    const int c1z{std::clamp(gz1, 0, kGridDim - 1)};
    const float h0{heights_[static_cast<size_t>(c0z) * kGridDim + static_cast<size_t>(c0x)]};
    const float h1{heights_[static_cast<size_t>(c1z) * kGridDim + static_cast<size_t>(c1x)]};
    if (std::abs(h1 - h0) < 0.35f) {
        return;
    }

    const int pad{static_cast<int>(std::ceil(halfWidth)) + 1};
    const int minX{std::max(0, std::min(c0x, c1x) - pad)};
    const int maxX{std::min(kGridDim - 1, std::max(c0x, c1x) + pad)};
    const int minZ{std::max(0, std::min(c0z, c1z) - pad)};
    const int maxZ{std::min(kGridDim - 1, std::max(c0z, c1z) + pad)};

    const glm::vec2 p0{static_cast<float>(c0x), static_cast<float>(c0z)};
    const glm::vec2 p1{static_cast<float>(c1x), static_cast<float>(c1z)};
    const glm::vec2 seg{p1 - p0};
    const float segLenSq{std::max(1.0f, glm::dot(seg, seg))};

    for (int pz{minZ}; pz <= maxZ; ++pz) {
        for (int px{minX}; px <= maxX; ++px) {
            const glm::vec2 p{static_cast<float>(px), static_cast<float>(pz)};
            const float t{std::clamp(glm::dot(p - p0, seg) / segLenSq, 0.0f, 1.0f)};
            const glm::vec2 proj{p0 + seg * t};
            const float dist{glm::length(p - proj)};
            if (dist <= halfWidth) {
                const float targetH{std::lerp(h0, h1, t)};
                const float w{1.0f - SmoothStep(halfWidth * 0.45f, halfWidth, dist)};
                auto& h{heights_[static_cast<size_t>(pz) * kGridDim + static_cast<size_t>(px)]};
                h = std::lerp(h, targetH, w * 0.85f);
            }
        }
    }
    RecomputeChunkBounds();
    MarkChunkDirtyForGrid((c0x + c1x) / 2, (c0z + c1z) / 2, std::max(maxX - minX, maxZ - minZ) / 2 + 2);
    heightDirty_ = true;
}

void TerrainWorld::AccumulateDesireHeat(float worldX, float worldZ, float amount) {
    const int gx{
        std::clamp(static_cast<int>(std::floor(worldX + static_cast<float>(kHalfSizeMeters))), 0, kSplatDim - 1)};
    const int gz{
        std::clamp(static_cast<int>(std::floor(worldZ + static_cast<float>(kHalfSizeMeters))), 0, kSplatDim - 1)};
    float& heat{desireHeat_[static_cast<size_t>(gz) * kSplatDim + static_cast<size_t>(gx)]};
    heat = std::min(1.0f, heat + amount);
}

void TerrainWorld::FlushDesireWearToSplat() {
    bool changed{false};
    for (int gz{0}; gz < kSplatDim; ++gz) {
        for (int gx{0}; gx < kSplatDim; ++gx) {
            const size_t cIdx{static_cast<size_t>(gz) * kSplatDim + static_cast<size_t>(gx)};
            const float heat{desireHeat_[cIdx]};
            if (heat < 0.35f) {
                continue;
            }
            const size_t sIdx{cIdx * 4u};
            if (splatmapRgba_[sIdx + 0] < 140 || splatmapRgba_[sIdx + 2] > 50 || splatmapRgba_[sIdx + 3] > 60) {
                continue;
            }
            const float wear{std::clamp((heat - 0.35f) * 0.85f, 0.0f, 0.58f)};
            const uint8_t targetG{static_cast<uint8_t>(std::round(255.0f * wear))};
            if (targetG <= splatmapRgba_[sIdx + 1] + 4) {
                continue;
            }
            splatmapRgba_[sIdx + 1] = targetG;
            splatmapRgba_[sIdx + 0] = static_cast<uint8_t>(255 - targetG);
            const float wx{static_cast<float>(gx - kHalfSizeMeters) + 0.5f};
            const float wz{static_cast<float>(gz - kHalfSizeMeters) + 0.5f};
            PaintHiResDisc(wx, wz, 0.72f, splatmapRgba_[sIdx + 0], splatmapRgba_[sIdx + 1], 0, 0);
            changed = true;
        }
    }
    if (changed) {
        splatmapDirty_ = true;
    }
}

void TerrainWorld::BakeContactAoBox(float worldX, float worldZ, float halfX, float halfZ, float strength) {
    const float s{static_cast<float>(kHiResSplatDim) / static_cast<float>(kWorldSizeMeters)};
    const int minX{
        std::clamp(static_cast<int>(std::floor((worldX - halfX - 0.8f + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int maxX{
        std::clamp(static_cast<int>(std::ceil((worldX + halfX + 0.8f + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int minZ{
        std::clamp(static_cast<int>(std::floor((worldZ - halfZ - 0.8f + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int maxZ{
        std::clamp(static_cast<int>(std::ceil((worldZ + halfZ + 0.8f + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    for (int z{minZ}; z <= maxZ; ++z) {
        const float wz{(static_cast<float>(z) + 0.5f) / s - static_cast<float>(kHalfSizeMeters)};
        for (int x{minX}; x <= maxX; ++x) {
            const float wx{(static_cast<float>(x) + 0.5f) / s - static_cast<float>(kHalfSizeMeters)};
            const float dx{std::max(0.0f, std::abs(wx - worldX) - halfX)};
            const float dz{std::max(0.0f, std::abs(wz - worldZ) - halfZ)};
            const float d{std::hypot(dx, dz)};
            if (d < 0.85f) {
                const float factor{1.0f - strength * (1.0f - SmoothStep(0.0f, 0.85f, d))};
                auto& v{contactAoR8_[static_cast<size_t>(z) * kHiResSplatDim + static_cast<size_t>(x)]};
                v = std::min(v, static_cast<uint8_t>(std::clamp(factor * 255.0f, 0.0f, 255.0f)));
            }
        }
    }
    aoDirty_ = true;
}

void TerrainWorld::BakeContactAoCircle(float worldX, float worldZ, float radiusMeters, float strength) {
    const float s{static_cast<float>(kHiResSplatDim) / static_cast<float>(kWorldSizeMeters)};
    const int minX{
        std::clamp(static_cast<int>(std::floor((worldX - radiusMeters + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int maxX{
        std::clamp(static_cast<int>(std::ceil((worldX + radiusMeters + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int minZ{
        std::clamp(static_cast<int>(std::floor((worldZ - radiusMeters + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int maxZ{
        std::clamp(static_cast<int>(std::ceil((worldZ + radiusMeters + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    for (int z{minZ}; z <= maxZ; ++z) {
        const float wz{(static_cast<float>(z) + 0.5f) / s - static_cast<float>(kHalfSizeMeters)};
        for (int x{minX}; x <= maxX; ++x) {
            const float wx{(static_cast<float>(x) + 0.5f) / s - static_cast<float>(kHalfSizeMeters)};
            const float d{std::hypot(wx - worldX, wz - worldZ)};
            if (d < radiusMeters) {
                const float factor{1.0f - strength * (1.0f - SmoothStep(0.0f, radiusMeters, d))};
                auto& v{contactAoR8_[static_cast<size_t>(z) * kHiResSplatDim + static_cast<size_t>(x)]};
                v = std::min(v, static_cast<uint8_t>(std::clamp(factor * 255.0f, 0.0f, 255.0f)));
            }
        }
    }
    splatmapDirty_ = true;
}

void TerrainWorld::PaintHiResDisc(float worldX, float worldZ, float radiusMeters, uint8_t r, uint8_t g, uint8_t b,
                                  uint8_t a) {
    const float s{static_cast<float>(kHiResSplatDim) / static_cast<float>(kWorldSizeMeters)};
    const float rPad{radiusMeters + 0.5f};
    const int minX{
        std::clamp(static_cast<int>(std::floor((worldX - rPad + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int maxX{
        std::clamp(static_cast<int>(std::ceil((worldX + rPad + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int minZ{
        std::clamp(static_cast<int>(std::floor((worldZ - rPad + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    const int maxZ{
        std::clamp(static_cast<int>(std::ceil((worldZ + rPad + kHalfSizeMeters) * s)), 0, kHiResSplatDim - 1)};
    for (int z{minZ}; z <= maxZ; ++z) {
        const float wz{(static_cast<float>(z) + 0.5f) / s - static_cast<float>(kHalfSizeMeters)};
        for (int x{minX}; x <= maxX; ++x) {
            const float wx{(static_cast<float>(x) + 0.5f) / s - static_cast<float>(kHalfSizeMeters)};
            const float wobble{(ValueNoise(wx * 0.9f, wz * 0.9f, seed_ + 99u) - 0.5f) * 0.35f};
            const float dist{std::hypot(wx - worldX, wz - worldZ) + wobble};
            if (dist > rPad)
                continue;
            const float falloff{1.0f - SmoothStep(std::max(0.1f, radiusMeters * 0.35f), rPad, dist)};
            const size_t idx{(static_cast<size_t>(z) * kHiResSplatDim + static_cast<size_t>(x)) * 4u};
            hiResSplatRgba_[idx + 0] =
                static_cast<uint8_t>(std::lerp(float(hiResSplatRgba_[idx + 0]), float(r), falloff));
            hiResSplatRgba_[idx + 1] =
                static_cast<uint8_t>(std::lerp(float(hiResSplatRgba_[idx + 1]), float(g), falloff));
            hiResSplatRgba_[idx + 2] =
                static_cast<uint8_t>(std::lerp(float(hiResSplatRgba_[idx + 2]), float(b), falloff));
            hiResSplatRgba_[idx + 3] =
                static_cast<uint8_t>(std::lerp(float(hiResSplatRgba_[idx + 3]), float(a), falloff));
        }
    }
}

void TerrainWorld::RebuildHiResFromCoarse() {
    hiResSplatRgba_.resize(static_cast<size_t>(kHiResSplatDim) * kHiResSplatDim * 4u);
    for (int z{0}; z < kHiResSplatDim; ++z) {
        const float cz{(static_cast<float>(z) + 0.5f) * 0.5f - 0.5f};
        const int z0{std::clamp(static_cast<int>(std::floor(cz)), 0, kSplatDim - 1)};
        const int z1{std::clamp(z0 + 1, 0, kSplatDim - 1)};
        const float fz{std::clamp(cz - static_cast<float>(z0), 0.0f, 1.0f)};
        for (int x{0}; x < kHiResSplatDim; ++x) {
            const float cx{(static_cast<float>(x) + 0.5f) * 0.5f - 0.5f};
            const int x0{std::clamp(static_cast<int>(std::floor(cx)), 0, kSplatDim - 1)};
            const int x1{std::clamp(x0 + 1, 0, kSplatDim - 1)};
            const float fx{std::clamp(cx - static_cast<float>(x0), 0.0f, 1.0f)};

            const size_t i00{(static_cast<size_t>(z0) * kSplatDim + static_cast<size_t>(x0)) * 4u};
            const size_t i10{(static_cast<size_t>(z0) * kSplatDim + static_cast<size_t>(x1)) * 4u};
            const size_t i01{(static_cast<size_t>(z1) * kSplatDim + static_cast<size_t>(x0)) * 4u};
            const size_t i11{(static_cast<size_t>(z1) * kSplatDim + static_cast<size_t>(x1)) * 4u};
            const size_t dst{(static_cast<size_t>(z) * kHiResSplatDim + static_cast<size_t>(x)) * 4u};
            for (size_t c{0}; c < 4; ++c) {
                const float h0{std::lerp(float(splatmapRgba_[i00 + c]), float(splatmapRgba_[i10 + c]), fx)};
                const float h1{std::lerp(float(splatmapRgba_[i01 + c]), float(splatmapRgba_[i11 + c]), fx)};
                hiResSplatRgba_[dst + c] = static_cast<uint8_t>(std::clamp(std::lerp(h0, h1, fz), 0.0f, 255.0f));
            }
        }
    }
}

float TerrainWorld::HeightAt(float x, float z) const noexcept {
    const float cx{std::clamp(x, -128.0f, 127.999f)};
    const float cz{std::clamp(z, -128.0f, 127.999f)};
    const float gxF{cx + static_cast<float>(kHalfSizeMeters)};
    const float gzF{cz + static_cast<float>(kHalfSizeMeters)};
    const int gx{std::clamp(static_cast<int>(std::floor(gxF)), 0, kGridDim - 2)};
    const int gz{std::clamp(static_cast<int>(std::floor(gzF)), 0, kGridDim - 2)};
    const float fx{gxF - static_cast<float>(gx)};
    const float fz{gzF - static_cast<float>(gz)};

    const float h00{heights_[static_cast<size_t>(gz) * kGridDim + static_cast<size_t>(gx)]};
    const float h10{heights_[static_cast<size_t>(gz) * kGridDim + static_cast<size_t>(gx + 1)]};
    const float h01{heights_[static_cast<size_t>(gz + 1) * kGridDim + static_cast<size_t>(gx)]};
    const float h11{heights_[static_cast<size_t>(gz + 1) * kGridDim + static_cast<size_t>(gx + 1)]};

    const float hx0{h00 + (h10 - h00) * fx};
    const float hx1{h01 + (h11 - h01) * fx};
    return hx0 + (hx1 - hx0) * fz;
}

glm::vec3 TerrainWorld::NormalAt(float x, float z) const noexcept {
    constexpr float eps{0.5f};
    const float hL{HeightAt(x - eps, z)};
    const float hR{HeightAt(x + eps, z)};
    const float hD{HeightAt(x, z - eps)};
    const float hU{HeightAt(x, z + eps)};
    return glm::normalize(glm::vec3{hL - hR, 2.0f * eps, hD - hU});
}

void TerrainWorld::PaintRoad(int gx, int gz, int radiusCells, bool cobble) {
    const int rad{std::max(1, radiusCells)};
    for (int dz{-rad}; dz <= rad; ++dz) {
        const int pz{gz + dz};
        if (pz < 0 || pz >= kSplatDim)
            continue;
        for (int dx{-rad}; dx <= rad; ++dx) {
            const int px{gx + dx};
            if (px < 0 || px >= kSplatDim)
                continue;
            const float dist{std::hypot(static_cast<float>(dx), static_cast<float>(dz))};
            if (dist > static_cast<float>(rad) + 0.35f)
                continue;
            const float falloff{1.0f - SmoothStep(0.35f, static_cast<float>(rad) + 0.35f, dist)};
            const size_t idx{(static_cast<size_t>(pz) * kSplatDim + static_cast<size_t>(px)) * 4u};
            const uint8_t targetG{cobble ? uint8_t{35} : uint8_t{235}};
            const uint8_t targetB{cobble ? uint8_t{210} : uint8_t{0}};
            const uint8_t targetR{static_cast<uint8_t>(255 - targetG - targetB)};

            splatmapRgba_[idx + 0] =
                static_cast<uint8_t>(std::lerp(float(splatmapRgba_[idx + 0]), float(targetR), falloff));
            splatmapRgba_[idx + 1] =
                static_cast<uint8_t>(std::lerp(float(splatmapRgba_[idx + 1]), float(targetG), falloff));
            splatmapRgba_[idx + 2] =
                static_cast<uint8_t>(std::lerp(float(splatmapRgba_[idx + 2]), float(targetB), falloff));
            splatmapRgba_[idx + 3] = static_cast<uint8_t>(std::lerp(float(splatmapRgba_[idx + 3]), 0.0f, falloff));
        }
    }
    const float wx{static_cast<float>(gx - kHalfSizeMeters) + 0.5f};
    const float wz{static_cast<float>(gz - kHalfSizeMeters) + 0.5f};
    const uint8_t targetG{cobble ? uint8_t{35} : uint8_t{235}};
    const uint8_t targetB{cobble ? uint8_t{210} : uint8_t{0}};
    const uint8_t targetR{static_cast<uint8_t>(255 - targetG - targetB)};
    PaintHiResDisc(wx, wz, static_cast<float>(rad) + 0.25f, targetR, targetG, targetB, 0);
    splatmapDirty_ = true;
}

void TerrainWorld::PaintRect(int minGx, int minGz, int maxGx, int maxGz, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const int x0{std::clamp(minGx, 0, kSplatDim - 1)};
    const int z0{std::clamp(minGz, 0, kSplatDim - 1)};
    const int x1{std::clamp(maxGx, 0, kSplatDim - 1)};
    const int z1{std::clamp(maxGz, 0, kSplatDim - 1)};
    for (int gz{z0}; gz <= z1; ++gz) {
        for (int gx{x0}; gx <= x1; ++gx) {
            const size_t idx{(static_cast<size_t>(gz) * kSplatDim + static_cast<size_t>(gx)) * 4u};
            splatmapRgba_[idx + 0] = r;
            splatmapRgba_[idx + 1] = g;
            splatmapRgba_[idx + 2] = b;
            splatmapRgba_[idx + 3] = a;
            for (int sy{0}; sy < 2; ++sy) {
                for (int sx{0}; sx < 2; ++sx) {
                    const size_t hIdx{
                        (static_cast<size_t>(gz * 2 + sy) * kHiResSplatDim + static_cast<size_t>(gx * 2 + sx)) * 4u};
                    hiResSplatRgba_[hIdx + 0] = r;
                    hiResSplatRgba_[hIdx + 1] = g;
                    hiResSplatRgba_[hIdx + 2] = b;
                    hiResSplatRgba_[hIdx + 3] = a;
                }
            }
        }
    }
    splatmapDirty_ = true;
}

const bgl::core::AABB& TerrainWorld::GetChunkBounds(int chunkX, int chunkZ) const noexcept {
    const int cx{std::clamp(chunkX, 0, kChunksPerAxis - 1)};
    const int cz{std::clamp(chunkZ, 0, kChunksPerAxis - 1)};
    return chunkBounds_[static_cast<size_t>(cz) * kChunksPerAxis + static_cast<size_t>(cx)];
}

std::string TerrainWorld::SerializeLandscapeJson() const {
    nlohmann::json root{};
    root["seed"] = seed_;
    root["grid_dim"] = kGridDim;
    root["splat_dim"] = kSplatDim;
    // Store heights quantized to millimeters as integers for compact JSON persistence
    std::vector<int32_t> hMm{};
    hMm.reserve(heights_.size());
    for (const float h : heights_) {
        hMm.push_back(static_cast<int32_t>(std::llround(h * 1000.0f)));
    }
    root["heights_mm"] = std::move(hMm);
    root["splat_rgba"] = splatmapRgba_;
    return root.dump();
}

bgl::core::Result<void> TerrainWorld::DeserializeLandscapeJson(std::string_view jsonText) {
    nlohmann::json root = nlohmann::json::parse(jsonText.begin(), jsonText.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected("Invalid landscape JSON");
    }
    seed_ = root.value("seed", 42019u);
    if (root.contains("heights_mm") && root["heights_mm"].is_array() &&
        root["heights_mm"].size() == static_cast<size_t>(kGridDim) * kGridDim) {
        const auto& arr{root["heights_mm"]};
        heights_.resize(arr.size());
        for (size_t i{0}; i < arr.size(); ++i) {
            heights_[i] = static_cast<float>(arr[i].get<int32_t>()) * 0.001f;
        }
    }
    if (root.contains("splat_rgba") && root["splat_rgba"].is_array() &&
        root["splat_rgba"].size() == static_cast<size_t>(kSplatDim) * kSplatDim * 4u) {
        splatmapRgba_ = root["splat_rgba"].get<std::vector<uint8_t>>();
    }
    RecomputeChunkBounds();
    RebuildHiResFromCoarse();
    splatmapDirty_ = true;
    heightDirty_ = true;
    return {};
}

} // namespace medieval::sim
