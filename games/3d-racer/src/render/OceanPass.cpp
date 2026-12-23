/**
 * @file OceanPass.cpp
 * @brief Builds depth-tagged ocean grid and renders stylized tropical surf inside OnRenderTransparent.
 */
#include "render/OceanPass.hpp"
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

[[nodiscard]] float WarpOceanCoord(float u, float center, float innerHalf, float outerExtra) noexcept {
    const float a{std::abs(u)};
    const float s{(u < 0.0f) ? -1.0f : 1.0f};
    return center + s * (innerHalf * a + outerExtra * a * a * a);
}

} // namespace

OceanPass::~OceanPass() {
    Shutdown();
}

bgl::core::Result<void> OceanPass::Initialize(bgl::rhi::Device* device, uint32_t sampleCount,
                                              const sim::TrackSpline& track, float oceanLevelY, std::string_view biome) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("OceanPass requires a valid RHI device");
    }
    device_ = device;
    oceanLevelY_ = oceanLevelY;

    auto shRes{LoadRacerShader(device_, "ocean.wgsl", "OceanShader", true)};
    if (!shRes) {
        return std::unexpected(std::format("OceanPass shader failed: {}", shRes.error()));
    }
    shader_ = std::move(*shRes);

    const std::array<bgl::rhi::BindGroupLayoutEntry, 3> entries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::VertexFragment, false,
                                                      sizeof(OceanUniforms)),
        bgl::rhi::BindGroupLayoutEntry::Texture(1, bgl::rhi::ShaderStage::Fragment, bgl::rhi::TextureSampleType::Float,
                                                bgl::rhi::TextureViewDimension::ViewCube),
        bgl::rhi::BindGroupLayoutEntry::Sampler(2, bgl::rhi::ShaderStage::Fragment,
                                                bgl::rhi::SamplerBindingType::Filtering),
    }};
    auto bglRes{device_->CreateBindGroupLayout({.label = "OceanBgl", .entries = entries})};
    if (!bglRes) {
        return std::unexpected(bglRes.error());
    }
    bgl_ = std::move(*bglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 1> layouts{bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "OceanPipelineLayout", .bindGroupLayouts = layouts})};
    if (!plRes) {
        return std::unexpected(plRes.error());
    }
    pipelineLayout_ = std::move(*plRes);

    const std::array<bgl::rhi::VertexAttribute, 2> attrs{{
        {bgl::rhi::VertexFormat::Float32x3, offsetof(OceanVertex, position), 0},
        {bgl::rhi::VertexFormat::Float32, offsetof(OceanVertex, shoreDepth), 1},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(OceanVertex),
            .stepMode = bgl::rhi::VertexStepMode::Vertex,
            .attributes = attrs,
        },
    }};
    const std::array<bgl::rhi::ColorTargetState, 1> colorTargets{{
        {
            .format = bgl::gpu::Context::GetHdrFormat(),
            .blend = bgl::rhi::BlendState::AlphaBlend(),
            .writeMask = bgl::rhi::ColorWriteMask::All,
        },
    }};
    const bgl::rhi::DepthStencilState depthState{
        .format = bgl::rhi::Format::Depth32Float,
        .depthWriteEnabled = false,
        .depthCompare = bgl::rhi::CompareOp::LessEqual,
    };

    auto pipeRes{device_->CreateRenderPipeline({
        .label = "OceanPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_ocean",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_ocean",
        .colorTargets = colorTargets,
        .depthStencil = depthState,
        .topology = bgl::rhi::Topology::TriangleList,
        .cullMode = bgl::rhi::CullMode::None,
        .sampleCount = std::max(1u, sampleCount),
    })};
    if (!pipeRes) {
        return std::unexpected(pipeRes.error());
    }
    pipeline_ = std::move(*pipeRes);

    auto uboRes{device_->CreateBuffer({
        .label = "OceanUniforms",
        .size = sizeof(OceanUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    if (envView_ && envSampler_) {
        SetEnvironmentCubemap(envView_, envSampler_);
    }
    return RebuildGeometry(track, oceanLevelY, biome);
}

void OceanPass::SetEnvironmentCubemap(bgl::rhi::TextureViewHandle envView, bgl::rhi::SamplerHandle sampler) {
    envView_ = envView;
    envSampler_ = sampler;
    if (!device_ || !device_->IsValid() || !bgl_ || !uniformBuffer_ || !envView_ || !envSampler_) {
        return;
    }
    const std::array<bgl::rhi::BindGroupEntry, 3> entries{{
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(OceanUniforms)),
        bgl::rhi::BindGroupEntry::TextureView(1, envView_),
        bgl::rhi::BindGroupEntry::Sampler(2, envSampler_),
    }};
    auto bgRes{device_->CreateBindGroup({.label = "OceanBg", .layout = bgl_.Get(), .entries = entries})};
    if (bgRes) {
        bindGroup_ = std::move(*bgRes);
    }
}

bgl::core::Result<void> OceanPass::RebuildGeometry(const sim::TrackSpline& track, float oceanLevelY,
                                                   std::string_view biome) {
    chunks_.clear();
    vb_.Reset();
    ib_.Reset();
    indexCount_ = 0;
    oceanLevelY_ = oceanLevelY;
    if (!device_ || !device_->IsValid()) {
        return {};
    }

    constexpr int kGridN{256};
    constexpr int kChunkCount{8};
    constexpr int kCellsPerChunk{kGridN / kChunkCount};
    constexpr float kCenterX{260.0f};
    constexpr float kCenterZ{-320.0f};
    constexpr float kInnerHalf{520.0f};
    constexpr float kOuterExtra{2100.0f};

    const size_t stride{static_cast<size_t>(kGridN + 1)};
    std::vector<float> xs(stride);
    std::vector<float> zs(stride);
    for (int i{0}; i <= kGridN; ++i) {
        const float u{(static_cast<float>(i) / static_cast<float>(kGridN)) * 2.0f - 1.0f};
        xs[static_cast<size_t>(i)] = WarpOceanCoord(u, kCenterX, kInnerHalf, kOuterExtra);
        zs[static_cast<size_t>(i)] = WarpOceanCoord(u, kCenterZ, kInnerHalf, kOuterExtra);
    }

    std::vector<OceanVertex> verts{};
    verts.reserve(stride * stride);
    std::vector<float> terrainYs(stride * stride, 0.0f);

    for (int iz{0}; iz <= kGridN; ++iz) {
        const float wz{zs[static_cast<size_t>(iz)]};
        for (int ix{0}; ix <= kGridN; ++ix) {
            const float wx{xs[static_cast<size_t>(ix)]};
            const float ty{EvaluateBiomeTerrainHeight(wx, wz, track, biome)};
            terrainYs[static_cast<size_t>(iz) * stride + static_cast<size_t>(ix)] = ty;
            const float depth{std::max(0.0f, oceanLevelY_ - ty)};
            verts.push_back(OceanVertex{.position = {wx, oceanLevelY_, wz}, .shoreDepth = depth});
        }
    }

    std::vector<uint32_t> indices{};
    indices.reserve(static_cast<size_t>(kGridN) * static_cast<size_t>(kGridN) * 6u);
    chunks_.reserve(static_cast<size_t>(kChunkCount * kChunkCount));

    for (int cz{0}; cz < kChunkCount; ++cz) {
        const int z0{cz * kCellsPerChunk};
        const int z1{z0 + kCellsPerChunk};
        for (int cx{0}; cx < kChunkCount; ++cx) {
            const int x0{cx * kCellsPerChunk};
            const int x1{x0 + kCellsPerChunk};
            const uint32_t firstIndex{static_cast<uint32_t>(indices.size())};
            for (int iz{z0}; iz < z1; ++iz) {
                for (int ix{x0}; ix < x1; ++ix) {
                    const uint32_t i00{
                        static_cast<uint32_t>(static_cast<size_t>(iz) * stride + static_cast<size_t>(ix))};
                    const uint32_t i10{i00 + 1u};
                    const uint32_t i01{i00 + static_cast<uint32_t>(stride)};
                    const uint32_t i11{i01 + 1u};
                    // Skip quads completely buried inland above ocean level
                    if (terrainYs[i00] > oceanLevelY_ + 0.8f && terrainYs[i10] > oceanLevelY_ + 0.8f &&
                        terrainYs[i01] > oceanLevelY_ + 0.8f && terrainYs[i11] > oceanLevelY_ + 0.8f) {
                        continue;
                    }
                    indices.push_back(i00);
                    indices.push_back(i01);
                    indices.push_back(i10);
                    indices.push_back(i10);
                    indices.push_back(i01);
                    indices.push_back(i11);
                }
            }
            const uint32_t count{static_cast<uint32_t>(indices.size()) - firstIndex};
            if (count > 0u) {
                OceanChunk oc{};
                oc.firstIndex = firstIndex;
                oc.indexCount = count;
                oc.bounds.minBound = {xs[static_cast<size_t>(x0)], oceanLevelY_ - 1.5f, zs[static_cast<size_t>(z0)]};
                oc.bounds.maxBound = {xs[static_cast<size_t>(x1)], oceanLevelY_ + 2.5f, zs[static_cast<size_t>(z1)]};
                chunks_.push_back(oc);
            }
        }
    }

    auto vbRes{device_->CreateBuffer({
        .label = "OceanVB",
        .size = verts.size() * sizeof(OceanVertex),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto ibRes{device_->CreateBuffer({
        .label = "OceanIB",
        .size = indices.size() * sizeof(uint32_t),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!vbRes || !ibRes) {
        return std::unexpected("Failed to allocate Ocean GPU buffers");
    }
    device_->WriteBuffer(vbRes->Get(), std::span<const OceanVertex>{verts});
    device_->WriteBuffer(ibRes->Get(), std::span<const uint32_t>{indices});
    vb_ = std::move(*vbRes);
    ib_ = std::move(*ibRes);
    indexCount_ = static_cast<uint32_t>(indices.size());

    BGL_LOG_INFO("OceanPass built {} ocean triangles across {} active chunks.", indexCount_ / 3u, chunks_.size());
    return {};
}

void OceanPass::Render(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView,
                       const glm::vec3& sunDir, float solarElev, const bgl::gpu::PipelineManager::HorizonFogConfig& fog,
                       float timeSec, float rainIntensity) {
    if (!pipeline_ || !bindGroup_ || !vb_ || !ib_ || indexCount_ == 0u || chunks_.empty()) {
        return;
    }
    const OceanUniforms ubo{
        .viewProj = frameView.viewProj,
        .oceanParams = {timeSec, oceanLevelY_, 1.0f, rainIntensity},
        .sunDir = {sunDir.x, sunDir.y, sunDir.z, solarElev},
        .cameraPos = {frameView.cameraPos.x, frameView.cameraPos.y, frameView.cameraPos.z, 0.0f},
        .horizonFogColor = {fog.color.x, fog.color.y, fog.color.z, fog.startDistance},
        .horizonFogParams = {fog.density, fog.maxBlend, 0.0f, 0.0f},
    };
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    const bgl::core::Frustum frustum{bgl::core::Frustum::FromViewProjection(frameView.viewProj)};
    transparentPass.SetPipeline(pipeline_.Get());
    transparentPass.SetBindGroup(0, bindGroup_.Get());
    transparentPass.SetVertexBuffer(0, vb_.Get());
    transparentPass.SetIndexBuffer(ib_.Get(), bgl::rhi::IndexFormat::Uint32);
    for (const auto& c : chunks_) {
        if (!frustum.IntersectsAABB(c.bounds)) {
            continue;
        }
        transparentPass.DrawIndexed(c.indexCount, 1u, c.firstIndex, 0, 0u);
    }
}

void OceanPass::Shutdown() noexcept {
    chunks_.clear();
    ib_.Reset();
    vb_.Reset();
    indexCount_ = 0;
    bindGroup_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    bgl_.Reset();
    shader_.Reset();
    device_ = nullptr;
}

} // namespace racer::render
