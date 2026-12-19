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

float ComputeValleyHeight(float x, float z, uint32_t seed) noexcept {
    // 1. Flat central village plateau (r <= 28 m), rising gently into enclosing forested hills
    const float r{std::hypot(x, z)};
    const float hillMask{SmoothStep(28.0f, 66.0f, r)};
    const float outerR{std::max(0.0f, r - 52.0f)};
    const float fbm{Fbm2D(x * 0.022f, z * 0.022f, seed)};
    const float hills{hillMask * (2.6f * fbm + 0.0024f * outerR * outerR)};

    // 2. Terraced northwest quarry plateau (X in [-78, -32], Z in [-68, -22])
    const float qx{SmoothStep(-30.0f, -48.0f, x) * (1.0f - SmoothStep(-76.0f, -92.0f, x))};
    const float qz{SmoothStep(-20.0f, -38.0f, z) * (1.0f - SmoothStep(-66.0f, -82.0f, z))};
    const float rawQuarry{9.0f * qx * qz};
    // Quantize slightly into rock ledges for terraced quarry look (like pics/image copy 2.png)
    const float quarryStep{std::lerp(rawQuarry, std::round(rawQuarry / 2.2f) * 2.2f, 0.55f)};

    // 3. Winding creek (Z ~= 18 m, bridge at X=0)
    const float distRiver{std::abs(z - RiverCenterZ(x))};
    const float riverCarve{-1.65f * (1.0f - SmoothStep(2.2f, 5.8f, distRiver))};

    // 4. Small village pond in the western meadow (-28, 8) (like pics/image.png background)
    const float distPond{std::hypot((x + 28.0f) * 0.85f, z - 8.0f)};
    const float pondCarve{-1.55f * (1.0f - SmoothStep(3.5f, 7.2f, distPond))};

    return hills + quarryStep + std::min(riverCarve, pondCarve);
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

    // Cobblestone plaza in village center
    PaintRect(123, 121, 134, 131, 15, 45, 195, 0);
    splatmapDirty_ = true;
    heightDirty_ = true;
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
    heightDirty_ = true;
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
    splatmapDirty_ = true;
    heightDirty_ = true;
    return {};
}

} // namespace medieval::sim
