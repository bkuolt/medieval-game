/**
 * @file TerrainWorld.cpp
 * @brief Implementation of deterministic valley heightmap, normal evaluation, and dynamic splatmap.
 */
#include "sim/TerrainWorld.hpp"
#include <algorithm>
#include <cmath>

namespace medieval::sim {

namespace {

float SmoothStep(float e0, float e1, float x) noexcept {
    const float t{std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f)};
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

float RiverCenterZ(float x) noexcept {
    return 18.0f + 8.0f * std::sin(x * 0.045f);
}

float ComputeValleyHeight(float x, float z) noexcept {
    // 1. Gentle valley hills (flat village plaza for r <= 24 m)
    const float r{std::hypot(x, z)};
    const float hillMask{SmoothStep(24.0f, 55.0f, r)};
    const float outerR{std::max(0.0f, r - 60.0f)};
    const float hills{hillMask * (1.8f * std::sin(x * 0.035f) * std::cos(z * 0.032f) + 0.0018f * outerR * outerR)};

    // 2. Northwest quarry plateau (X in [-78, -32], Z in [-68, -22]) rising to +9.0 m
    const float qx{SmoothStep(-32.0f, -52.0f, x) * (1.0f - SmoothStep(-78.0f, -92.0f, x))};
    const float qz{SmoothStep(-22.0f, -42.0f, z) * (1.0f - SmoothStep(-68.0f, -82.0f, z))};
    const float quarryStep{9.0f * qx * qz};

    // 3. Creek channel (center around Z ~= 18 m, crossed at X = 0, Z = 18 m)
    const float distRiver{std::abs(z - RiverCenterZ(x))};
    const float riverCarve{-1.65f * (1.0f - SmoothStep(2.2f, 5.8f, distRiver))};

    return hills + quarryStep + riverCarve;
}

TerrainWorld::TerrainWorld() {
    Initialize();
}

void TerrainWorld::Initialize() {
    heights_.resize(static_cast<size_t>(kGridDim) * kGridDim);
    for (int gz{0}; gz < kGridDim; ++gz) {
        const float wz{static_cast<float>(gz - kHalfSizeMeters)};
        for (int gx{0}; gx < kGridDim; ++gx) {
            const float wx{static_cast<float>(gx - kHalfSizeMeters)};
            heights_[static_cast<size_t>(gz) * kGridDim + static_cast<size_t>(gx)] = ComputeValleyHeight(wx, wz);
        }
    }

    // Compute per-chunk AABBs
    for (int cz{0}; cz < kChunksPerAxis; ++cz) {
        for (int cx{0}; cx < kChunksPerAxis; ++cx) {
            float minY{1e9f};
            float maxY{-1e9f};
            const int startX{cx * kChunkQuads};
            const int startZ{cz * kChunkQuads};
            for (int lz{0}; lz <= kChunkQuads; ++lz) {
                for (int lx{0}; lx <= kChunkQuads; ++lx) {
                    const float h{heights_[static_cast<size_t>(startZ + lz) * kGridDim + static_cast<size_t>(startX + lx)]};
                    minY = std::min(minY, h);
                    maxY = std::max(maxY, h);
                }
            }
            const float minX{static_cast<float>(startX - kHalfSizeMeters)};
            const float minZ{static_cast<float>(startZ - kHalfSizeMeters)};
            chunkBounds_[static_cast<size_t>(cz) * kChunksPerAxis + static_cast<size_t>(cx)] = bgl::core::AABB{
                .minBound = {minX, minY - 0.5f, minZ},
                .maxBound = {minX + static_cast<float>(kChunkQuads), maxY + 0.5f, minZ + static_cast<float>(kChunkQuads)},
            };
        }
    }

    // Initialize 256x256 RGBA8 splatmap: R=Grass, G=Dirt, B=Cobble, A=Rock
    splatmapRgba_.resize(static_cast<size_t>(kSplatDim) * kSplatDim * 4u);
    for (int gz{0}; gz < kSplatDim; ++gz) {
        const float wz{static_cast<float>(gz - kHalfSizeMeters) + 0.5f};
        for (int gx{0}; gx < kSplatDim; ++gx) {
            const float wx{static_cast<float>(gx - kHalfSizeMeters) + 0.5f};
            const float h{HeightAt(wx, wz)};
            const glm::vec3 n{NormalAt(wx, wz)};
            const float distRiver{std::abs(wz - RiverCenterZ(wx))};

            uint8_t r{235};
            uint8_t g{20};
            uint8_t b{0};
            uint8_t a{0};

            if (n.y < 0.78f) {
                const float rockW{std::clamp((0.82f - n.y) * 5.0f, 0.0f, 1.0f)};
                a = static_cast<uint8_t>(255.0f * rockW);
                r = static_cast<uint8_t>(255.0f * (1.0f - rockW));
                g = 0;
            } else if (distRiver < 4.5f || h < -0.55f) {
                const float shoreW{std::clamp(1.0f - (distRiver - 1.8f) / 3.0f, 0.0f, 1.0f)};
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

    // Subtle cobblestone plaza right in front of the starter bakery
    PaintRect(125, 125, 131, 132, 15, 45, 195, 0);
    splatmapDirty_ = true;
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
        if (pz < 0 || pz >= kSplatDim) {
            continue;
        }
        for (int dx{-rad}; dx <= rad; ++dx) {
            const int px{gx + dx};
            if (px < 0 || px >= kSplatDim) {
                continue;
            }
            const float dist{std::hypot(static_cast<float>(dx), static_cast<float>(dz))};
            if (dist > static_cast<float>(rad) + 0.35f) {
                continue;
            }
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
            splatmapRgba_[idx + 3] =
                static_cast<uint8_t>(std::lerp(float(splatmapRgba_[idx + 3]), 0.0f, falloff));
        }
    }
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
        }
    }
    splatmapDirty_ = true;
}

const bgl::core::AABB& TerrainWorld::GetChunkBounds(int chunkX, int chunkZ) const noexcept {
    const int cx{std::clamp(chunkX, 0, kChunksPerAxis - 1)};
    const int cz{std::clamp(chunkZ, 0, kChunksPerAxis - 1)};
    return chunkBounds_[static_cast<size_t>(cz) * kChunksPerAxis + static_cast<size_t>(cx)];
}

} // namespace medieval::sim
