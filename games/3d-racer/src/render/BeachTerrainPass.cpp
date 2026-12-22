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
        .format = bgl::rhi::Format::Depth24Plus,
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
    indexCount_ = 0;
    oceanLevelY_ = oceanLevelY;
    biomeId_ = static_cast<float>(BiomeNameToId(biome));
    if (!device_ || !device_->IsValid()) {
        return {};
    }

    // High-resolution non-linearly warped 320x320 grid: ~2.8 m cell size around corridor,
    // expanding smoothly to +-1600 m without seams or LOD cracks.
    constexpr int kGridN{320};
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
    indices.reserve(static_cast<size_t>(kGridN) * static_cast<size_t>(kGridN) * 6u);
    for (int iz{0}; iz < kGridN; ++iz) {
        for (int ix{0}; ix < kGridN; ++ix) {
            const uint32_t i00{static_cast<uint32_t>(static_cast<size_t>(iz) * stride + static_cast<size_t>(ix))};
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
    hdrPass.DrawIndexed(indexCount_);
}

void BeachTerrainPass::Shutdown() noexcept {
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
