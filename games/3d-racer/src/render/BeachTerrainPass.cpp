/**
 * @file BeachTerrainPass.cpp
 * @brief Warped high-resolution coastal terrain mesh builder & HDR render pass.
 */
#include "render/BeachTerrainPass.hpp"
#include "core/Log.hpp"
#include "gpu/Context.hpp"
#include "render/BiomeTerrainHeight.hpp"
#include "render/ShaderLoader.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <span>
#include <vector>

namespace racer::render {

namespace {

[[nodiscard]] float WarpCoord(float u, float center, float innerHalf, float outerExtra) noexcept {
    const float a{std::abs(u)};
    const float s{(u < 0.0f) ? -1.0f : 1.0f};
    return center + s * (innerHalf * a + outerExtra * a * a * a);
}

[[nodiscard]] float SmoothStep(float e0, float e1, float x) noexcept {
    const float t{std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f)};
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

BeachTerrainPass::~BeachTerrainPass() {
    Shutdown();
}

bgl::core::Result<void> BeachTerrainPass::Initialize(bgl::rhi::Device* device,
                                                     bgl::rhi::BindGroupLayoutHandle sceneGlobalsBgl,
                                                     uint32_t sampleCount, const sim::TrackSpline& track,
                                                     float oceanLevelY, std::string_view biome) {
    Shutdown();
    if (!device || !device->IsValid() || !sceneGlobalsBgl) {
        return std::unexpected("BeachTerrainPass requires a valid RHI device and sceneGlobalsBgl");
    }
    device_ = device;
    oceanLevelY_ = oceanLevelY;
    biomeId_ = static_cast<float>(BiomeNameToId(biome));

    auto shRes{LoadRacerShader(device_, "beach_terrain.wgsl", "BeachTerrainShader", true)};
    if (!shRes) {
        return std::unexpected(std::format("BeachTerrainPass shader failed: {}", shRes.error()));
    }
    shader_ = std::move(*shRes);

    const std::array<bgl::rhi::BindGroupLayoutEntry, 2> g1Entries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::VertexFragment, false,
                                                      sizeof(TerrainUniforms)),
        bgl::rhi::BindGroupLayoutEntry::Sampler(1, bgl::rhi::ShaderStage::Fragment,
                                                bgl::rhi::SamplerBindingType::Filtering),
    }};
    auto g1BglRes{device_->CreateBindGroupLayout({.label = "BeachTerrainGroup1Bgl", .entries = g1Entries})};
    if (!g1BglRes) {
        return std::unexpected(g1BglRes.error());
    }
    group1Bgl_ = std::move(*g1BglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 2> layouts{sceneGlobalsBgl, group1Bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "BeachTerrainPipelineLayout", .bindGroupLayouts = layouts})};
    if (!plRes) {
        return std::unexpected(plRes.error());
    }
    pipelineLayout_ = std::move(*plRes);

    const std::array<bgl::rhi::VertexAttribute, 3> attrs{{
        {bgl::rhi::VertexFormat::Float32x3, offsetof(TerrainVertex, position), 0},
        {bgl::rhi::VertexFormat::Float32x3, offsetof(TerrainVertex, normal), 1},
        {bgl::rhi::VertexFormat::Float32x4, offsetof(TerrainVertex, zones), 2},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(TerrainVertex),
            .stepMode = bgl::rhi::VertexStepMode::Vertex,
            .attributes = attrs,
        },
    }};
    const std::array<bgl::rhi::ColorTargetState, 1> colorTargets{{
        {
            .format = bgl::gpu::Context::GetHdrFormat(),
            .blend = std::nullopt,
            .writeMask = bgl::rhi::ColorWriteMask::All,
        },
    }};
    const bgl::rhi::DepthStencilState depthState{
        .format = bgl::rhi::Format::Depth32Float,
        .depthWriteEnabled = true,
        .depthCompare = bgl::rhi::CompareOp::Less,
    };

    auto pipeRes{device_->CreateRenderPipeline({
        .label = "BeachTerrainPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_terrain",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_terrain",
        .colorTargets = colorTargets,
        .depthStencil = depthState,
        .topology = bgl::rhi::Topology::TriangleList,
        .cullMode = bgl::rhi::CullMode::Back,
        .sampleCount = std::max(1u, sampleCount),
    })};
    if (!pipeRes) {
        return std::unexpected(pipeRes.error());
    }
    pipeline_ = std::move(*pipeRes);

    auto uboRes{device_->CreateBuffer({
        .label = "BeachTerrainUniforms",
        .size = sizeof(TerrainUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    auto sampRes{device_->CreateSampler({
        .label = "TerrainEnvLinearSampler",
        .addressModeU = bgl::rhi::AddressMode::ClampToEdge,
        .addressModeV = bgl::rhi::AddressMode::ClampToEdge,
        .addressModeW = bgl::rhi::AddressMode::ClampToEdge,
        .magFilter = bgl::rhi::FilterMode::Linear,
        .minFilter = bgl::rhi::FilterMode::Linear,
        .mipmapFilter = bgl::rhi::FilterMode::Linear,
    })};
    if (!sampRes) {
        return std::unexpected(sampRes.error());
    }
    envSampler_ = std::move(*sampRes);

    const std::array<bgl::rhi::BindGroupEntry, 2> g1BgEntries{{
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(TerrainUniforms)),
        bgl::rhi::BindGroupEntry::Sampler(1, envSampler_.Get()),
    }};
    auto g1BgRes{device_->CreateBindGroup(
        {.label = "BeachTerrainGroup1Bg", .layout = group1Bgl_.Get(), .entries = g1BgEntries})};
    if (!g1BgRes) {
        return std::unexpected(g1BgRes.error());
    }
    group1Bg_ = std::move(*g1BgRes);

    return RebuildGeometry(track, oceanLevelY, biome);
}

bgl::core::Result<void> BeachTerrainPass::RebuildGeometry(const sim::TrackSpline& track, float oceanLevelY,
                                                          std::string_view biome) {
    vb_.Reset();
    ib_.Reset();
    chunks_.clear();
    indexCount_ = 0;
    oceanLevelY_ = oceanLevelY;
    biomeId_ = static_cast<float>(BiomeNameToId(biome));
    if (!device_ || !device_->IsValid()) {
        return {};
    }

    // High-resolution non-linearly warped 448x448 grid split into 8x8 chunks (56x56 cells/chunk) with LOD0 + LOD1
    constexpr int kGridN{448};
    constexpr int kChunkCells{kGridN / kChunkCountPerSide}; // 56 (even -> LOD1 = 28x28)
    constexpr float kCenterX{165.0f};
    constexpr float kCenterZ{-165.0f};
    constexpr float kInnerHalf{460.0f};
    constexpr float kOuterExtra{1140.0f};

    const size_t stride{static_cast<size_t>(kGridN + 1)};
    std::vector<float> xs(stride);
    std::vector<float> zs(stride);
    for (int i{0}; i <= kGridN; ++i) {
        const float u{(static_cast<float>(i) / static_cast<float>(kGridN)) * 2.0f - 1.0f};
        xs[static_cast<size_t>(i)] = WarpCoord(u, kCenterX, kInnerHalf, kOuterExtra);
        zs[static_cast<size_t>(i)] = WarpCoord(u, kCenterZ, kInnerHalf, kOuterExtra);
    }

    std::vector<float> heights(stride * stride, 0.0f);
    for (int iz{0}; iz <= kGridN; ++iz) {
        const float wz{zs[static_cast<size_t>(iz)]};
        for (int ix{0}; ix <= kGridN; ++ix) {
            const float wx{xs[static_cast<size_t>(ix)]};
            heights[static_cast<size_t>(iz) * stride + static_cast<size_t>(ix)] =
                EvaluateBiomeTerrainHeight(wx, wz, track, biome);
        }
    }

    std::vector<TerrainVertex> verts{};
    verts.reserve(stride * stride);
    for (int iz{0}; iz <= kGridN; ++iz) {
        const int izM{std::max(0, iz - 1)};
        const int izP{std::min(kGridN, iz + 1)};
        const float dz{std::max(0.5f, zs[static_cast<size_t>(izP)] - zs[static_cast<size_t>(izM)])};
        for (int ix{0}; ix <= kGridN; ++ix) {
            const int ixM{std::max(0, ix - 1)};
            const int ixP{std::min(kGridN, ix + 1)};
            const float dx{std::max(0.5f, xs[static_cast<size_t>(ixP)] - xs[static_cast<size_t>(ixM)])};

            const float hC{heights[static_cast<size_t>(iz) * stride + static_cast<size_t>(ix)]};
            const float hL{heights[static_cast<size_t>(iz) * stride + static_cast<size_t>(ixM)]};
            const float hR{heights[static_cast<size_t>(iz) * stride + static_cast<size_t>(ixP)]};
            const float hD{heights[static_cast<size_t>(izM) * stride + static_cast<size_t>(ix)]};
            const float hU{heights[static_cast<size_t>(izP) * stride + static_cast<size_t>(ix)]};

            const glm::vec3 tX{dx, hR - hL, 0.0f};
            const glm::vec3 tZ{0.0f, hU - hD, dz};
            glm::vec3 nrm{glm::cross(tZ, tX)};
            const float nLen{glm::length(nrm)};
            nrm = (nLen > 1e-6f) ? (nrm / nLen) : glm::vec3{0.0f, 1.0f, 0.0f};
            if (nrm.y < 0.0f) {
                nrm = -nrm;
            }

            const float shoreSignedY{hC - oceanLevelY_};
            const float steepness{1.0f - nrm.y};
            const float cliffW{SmoothStep(0.16f, 0.42f, steepness)};
            const float sandW{(1.0f - cliffW) * (1.0f - SmoothStep(1.8f, 5.2f, shoreSignedY))};
            const float grassW{(1.0f - cliffW) * SmoothStep(1.4f, 4.6f, shoreSignedY)};

            verts.push_back(TerrainVertex{
                .position = {xs[static_cast<size_t>(ix)], hC, zs[static_cast<size_t>(iz)]},
                .normal = nrm,
                .zones = {sandW, cliffW, grassW, shoreSignedY},
            });
        }
    }

    std::vector<uint32_t> indices{};
    indices.reserve(static_cast<size_t>(kGridN) * static_cast<size_t>(kGridN) * 8u);
    chunks_.reserve(static_cast<size_t>(kChunkCountPerSide * kChunkCountPerSide));

    auto gridIdx = [stride](int ix, int iz) -> uint32_t {
        return static_cast<uint32_t>(static_cast<size_t>(iz) * stride + static_cast<size_t>(ix));
    };

    for (int cz{0}; cz < kChunkCountPerSide; ++cz) {
        const int z0{cz * kChunkCells};
        const int z1{z0 + kChunkCells};
        for (int cx{0}; cx < kChunkCountPerSide; ++cx) {
            const int x0{cx * kChunkCells};
            const int x1{x0 + kChunkCells};

            TerrainChunk chunk{};
            for (int iz{z0}; iz <= z1; ++iz) {
                for (int ix{x0}; ix <= x1; ++ix) {
                    chunk.bounds.Expand(verts[gridIdx(ix, iz)].position);
                }
            }
            chunk.bounds.minBound.y -= 1.5f;

            // LOD0: full 56x56 quads
            chunk.lod0FirstIndex = static_cast<uint32_t>(indices.size());
            for (int iz{z0}; iz < z1; ++iz) {
                for (int ix{x0}; ix < x1; ++ix) {
                    const uint32_t i00{gridIdx(ix, iz)};
                    const uint32_t i10{i00 + 1u};
                    const uint32_t i01{i00 + static_cast<uint32_t>(stride)};
                    const uint32_t i11{i01 + 1u};
                    indices.push_back(i00);
                    indices.push_back(i01);
                    indices.push_back(i10);
                    indices.push_back(i10);
                    indices.push_back(i01);
                    indices.push_back(i11);
                }
            }
            chunk.lod0IndexCount = static_cast<uint32_t>(indices.size()) - chunk.lod0FirstIndex;

            // LOD1: 28x28 quads + watertight perimeter skirts dropping -1.5 m to hide LOD0/LOD1 seam cracks
            chunk.lod1FirstIndex = static_cast<uint32_t>(indices.size());
            for (int iz{z0}; iz < z1; iz += 2) {
                for (int ix{x0}; ix < x1; ix += 2) {
                    const uint32_t i00{gridIdx(ix, iz)};
                    const uint32_t i10{gridIdx(ix + 2, iz)};
                    const uint32_t i01{gridIdx(ix, iz + 2)};
                    const uint32_t i11{gridIdx(ix + 2, iz + 2)};
                    indices.push_back(i00);
                    indices.push_back(i01);
                    indices.push_back(i10);
                    indices.push_back(i10);
                    indices.push_back(i01);
                    indices.push_back(i11);
                }
            }
            auto addEdgeSkirt = [&](int ax, int az, int bx, int bz) {
                const uint32_t topA{gridIdx(ax, az)};
                const uint32_t topB{gridIdx(bx, bz)};
                TerrainVertex botVA{verts[topA]};
                TerrainVertex botVB{verts[topB]};
                botVA.position.y -= 1.5f;
                botVB.position.y -= 1.5f;
                const uint32_t botA{static_cast<uint32_t>(verts.size())};
                verts.push_back(botVA);
                const uint32_t botB{static_cast<uint32_t>(verts.size())};
                verts.push_back(botVB);
                indices.push_back(topA);
                indices.push_back(botA);
                indices.push_back(topB);
                indices.push_back(topB);
                indices.push_back(botA);
                indices.push_back(botB);
            };
            for (int ix{x0}; ix < x1; ix += 2) {
                addEdgeSkirt(ix, z0, ix + 2, z0);
                addEdgeSkirt(ix + 2, z1, ix, z1);
            }
            for (int iz{z0}; iz < z1; iz += 2) {
                addEdgeSkirt(x0, iz + 2, x0, iz);
                addEdgeSkirt(x1, iz, x1, iz + 2);
            }
            chunk.lod1IndexCount = static_cast<uint32_t>(indices.size()) - chunk.lod1FirstIndex;
            chunks_.push_back(chunk);
        }
    }

    auto vbRes{device_->CreateBuffer({
        .label = "BeachTerrainVB",
        .size = verts.size() * sizeof(TerrainVertex),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto ibRes{device_->CreateBuffer({
        .label = "BeachTerrainIB",
        .size = indices.size() * sizeof(uint32_t),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!vbRes || !ibRes) {
        return std::unexpected("Failed to allocate BeachTerrain GPU buffers");
    }
    device_->WriteBuffer(vbRes->Get(), std::span<const TerrainVertex>{verts});
    device_->WriteBuffer(ibRes->Get(), std::span<const uint32_t>{indices});
    vb_ = std::move(*vbRes);
    ib_ = std::move(*ibRes);
    indexCount_ = static_cast<uint32_t>(indices.size());

    BGL_LOG_INFO("BeachTerrainPass built {} vertices, {} triangles.", verts.size(), indexCount_ / 3u);
    return {};
}

void BeachTerrainPass::Render(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView,
                              bgl::rhi::BindGroupHandle sceneGlobalsBg, const glm::mat4& lightViewProj, float timeSec) {
    if (!pipeline_ || !sceneGlobalsBg || !group1Bg_ || !vb_ || !ib_ || indexCount_ == 0u) {
        return;
    }
    const TerrainUniforms ubo{
        .viewProj = frameView.viewProj,
        .lightViewProj = lightViewProj,
        .params = {timeSec, oceanLevelY_, biomeId_, 0.0f},
    };
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    hdrPass.SetPipeline(pipeline_.Get());
    hdrPass.SetBindGroup(0, sceneGlobalsBg);
    hdrPass.SetBindGroup(1, group1Bg_.Get());
    hdrPass.SetVertexBuffer(0, vb_.Get());
    hdrPass.SetIndexBuffer(ib_.Get(), bgl::rhi::IndexFormat::Uint32);

    // Perf-8: per-chunk frustum culling + LOD0/LOD1 with 25 m hysteresis
    const bgl::core::Frustum frustum{bgl::core::Frustum::FromViewProjection(frameView.viewProj)};
    for (auto& chunk : chunks_) {
        if (!frustum.IntersectsAABB(chunk.bounds)) {
            continue;
        }
        const float dist{glm::distance(frameView.cameraPos, chunk.bounds.Center())};
        const float radius{glm::length(chunk.bounds.Extents())};
        const float threshold{chunk.wasLod0 ? (lod0DistM_ + 25.0f) : lod0DistM_};
        chunk.wasLod0 = ((dist - radius) < threshold);
        if (chunk.wasLod0) {
            hdrPass.DrawIndexed(chunk.lod0IndexCount, 1u, chunk.lod0FirstIndex, 0, 0);
        } else {
            hdrPass.DrawIndexed(chunk.lod1IndexCount, 1u, chunk.lod1FirstIndex, 0, 0);
        }
    }
}

void BeachTerrainPass::Shutdown() noexcept {
    chunks_.clear();
    ib_.Reset();
    vb_.Reset();
    indexCount_ = 0;
    group1Bg_.Reset();
    envSampler_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    group1Bgl_.Reset();
    shader_.Reset();
    device_ = nullptr;
}

} // namespace racer::render
