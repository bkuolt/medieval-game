/**
 * @file WaterPass.cpp
 * @brief Implementation of the creek water strip mesh and transparent water shader pass.
 */
#include "render/WaterPass.hpp"
#include "core/Log.hpp"
#include "gpu/Context.hpp"
#include "gpu/ShaderManager.hpp"
#include <algorithm>
#include <array>
#include <format>
#include <vector>

namespace medieval::render {

WaterPass::~WaterPass() {
    Shutdown();
}

bgl::core::Result<void> WaterPass::Initialize(bgl::rhi::Device* device, uint32_t sampleCount,
                                              const sim::TerrainWorld& terrain) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("WaterPass requires a valid RHI device");
    }
    device_ = device;

    auto shaderRes{bgl::gpu::ShaderManager::Instance().LoadAndCompile(device_, "water.wgsl", "WaterShader")};
    if (!shaderRes) {
        return std::unexpected(std::format("WaterPass shader failed: {}", shaderRes.error()));
    }
    shader_ = std::move(*shaderRes);

    const std::array<bgl::rhi::BindGroupLayoutEntry, 3> entries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::VertexFragment, false,
                                                      sizeof(WaterUniforms)),
        bgl::rhi::BindGroupLayoutEntry::Texture(1, bgl::rhi::ShaderStage::Fragment, bgl::rhi::TextureSampleType::Float,
                                                bgl::rhi::TextureViewDimension::ViewCube),
        bgl::rhi::BindGroupLayoutEntry::Sampler(2, bgl::rhi::ShaderStage::Fragment,
                                                bgl::rhi::SamplerBindingType::Filtering),
    }};
    auto bglRes{device_->CreateBindGroupLayout({.label = "WaterBgl", .entries = entries})};
    if (!bglRes) {
        return std::unexpected(bglRes.error());
    }
    bgl_ = std::move(*bglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 1> layouts{bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "WaterPipelineLayout", .bindGroupLayouts = layouts})};
    if (!plRes) {
        return std::unexpected(plRes.error());
    }
    pipelineLayout_ = std::move(*plRes);

    const std::array<bgl::rhi::VertexAttribute, 4> attrs{{
        {bgl::rhi::VertexFormat::Float32x3, offsetof(bgl::core::Vertex, position), 0},
        {bgl::rhi::VertexFormat::Float32x3, offsetof(bgl::core::Vertex, normal), 1},
        {bgl::rhi::VertexFormat::Float32x4, offsetof(bgl::core::Vertex, tangent), 2},
        {bgl::rhi::VertexFormat::Float32x2, offsetof(bgl::core::Vertex, uv), 3},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(bgl::core::Vertex),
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
        .format = bgl::rhi::Format::Depth24Plus,
        .depthWriteEnabled = false,
        .depthCompare = bgl::rhi::CompareOp::LessEqual,
    };

    auto pipeRes{device_->CreateRenderPipeline({
        .label = "WaterPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_water",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_water",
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
        .label = "WaterUniforms",
        .size = sizeof(WaterUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    // BindGroup is created once SetEnvironmentCubemap() supplies the cubemap view & sampler.
    if (envView_ && envSampler_) {
        SetEnvironmentCubemap(envView_, envSampler_);
    }

    // Build creek strip following RiverCenterZ(x) across X in [-128, 128]
    constexpr int kSegsX{144};
    constexpr int kSegsZ{14};
    constexpr float kHalfStripWidth{8.4f};

    std::vector<bgl::core::Vertex> verts{};
    verts.reserve(static_cast<size_t>(kSegsX + 1) * (kSegsZ + 1));

    for (int iz{0}; iz <= kSegsZ; ++iz) {
        const float v{static_cast<float>(iz) / static_cast<float>(kSegsZ)};
        const float offsetZ{(v * 2.0f - 1.0f) * kHalfStripWidth};
        for (int ix{0}; ix <= kSegsX; ++ix) {
            const float u{static_cast<float>(ix) / static_cast<float>(kSegsX)};
            const float wx{-128.0f + u * 256.0f};
            const float wz{sim::RiverCenterZ(wx) + offsetZ};
            const float bedDepth{std::max(0.0f, sim::TerrainWorld::kWaterLevel - terrain.HeightAt(wx, wz))};
            const float dzdx{sim::RiverCenterZ(wx + 0.5f) - sim::RiverCenterZ(wx - 0.5f)};
            const glm::vec2 flow{glm::normalize(glm::vec2{1.0f, dzdx})};

            bgl::core::Vertex vert{};
            vert.position = {wx, sim::TerrainWorld::kWaterLevel, wz};
            vert.normal = {0.0f, 1.0f, 0.0f};
            vert.tangent = {bedDepth, flow.x, flow.y, 0.0f};
            vert.uv = {u, v};
            verts.push_back(vert);
        }
    }

    std::vector<uint32_t> indices{};
    indices.reserve(static_cast<size_t>(kSegsX) * kSegsZ * 6u);
    constexpr int kStride{kSegsX + 1};
    for (int iz{0}; iz < kSegsZ; ++iz) {
        for (int ix{0}; ix < kSegsX; ++ix) {
            const uint32_t i00{static_cast<uint32_t>(iz * kStride + ix)};
            const uint32_t i10{i00 + 1u};
            const uint32_t i01{i00 + static_cast<uint32_t>(kStride)};
            const uint32_t i11{i01 + 1u};
            indices.push_back(i00);
            indices.push_back(i01);
            indices.push_back(i10);
            indices.push_back(i10);
            indices.push_back(i01);
            indices.push_back(i11);
        }
    }
    // Also append a disk/grid covering the western village pond at (-28, 8)
    constexpr int kPondSegs{22};
    constexpr float kPondRadius{10.5f};
    const uint32_t pondBaseVert{static_cast<uint32_t>(verts.size())};
    for (int iz{0}; iz <= kPondSegs; ++iz) {
        const float v{static_cast<float>(iz) / static_cast<float>(kPondSegs)};
        const float wz{8.0f + (v * 2.0f - 1.0f) * kPondRadius};
        for (int ix{0}; ix <= kPondSegs; ++ix) {
            const float u{static_cast<float>(ix) / static_cast<float>(kPondSegs)};
            const float wx{-28.0f + (u * 2.0f - 1.0f) * kPondRadius};
            const float bedDepth{std::max(0.0f, sim::TerrainWorld::kWaterLevel - terrain.HeightAt(wx, wz))};
            bgl::core::Vertex vert{};
            vert.position = {wx, sim::TerrainWorld::kWaterLevel, wz};
            vert.normal = {0.0f, 1.0f, 0.0f};
            vert.tangent = {bedDepth, 0.15f, 0.05f, 0.0f};
            vert.uv = {u, v};
            verts.push_back(vert);
        }
    }
    constexpr int kPondStride{kPondSegs + 1};
    for (int iz{0}; iz < kPondSegs; ++iz) {
        for (int ix{0}; ix < kPondSegs; ++ix) {
            const uint32_t i00{pondBaseVert + static_cast<uint32_t>(iz * kPondStride + ix)};
            const uint32_t i10{i00 + 1u};
            const uint32_t i01{i00 + static_cast<uint32_t>(kPondStride)};
            const uint32_t i11{i01 + 1u};
            indices.push_back(i00);
            indices.push_back(i01);
            indices.push_back(i10);
            indices.push_back(i10);
            indices.push_back(i01);
            indices.push_back(i11);
        }
    }

    // NW mountain tributary stream flowing downhill from (-64, -14) into the millpond at (-28, 6.5)
    constexpr int kStreamSegsX{44};
    constexpr int kStreamSegsZ{6};
    constexpr float kStreamHalfW{2.2f};
    const uint32_t streamBaseVert{static_cast<uint32_t>(verts.size())};
    for (int iz{0}; iz <= kStreamSegsZ; ++iz) {
        const float v{static_cast<float>(iz) / static_cast<float>(kStreamSegsZ)};
        const float offZ{(v * 2.0f - 1.0f) * kStreamHalfW};
        const float edgeFactor{1.0f - std::abs(v * 2.0f - 1.0f)};
        for (int ix{0}; ix <= kStreamSegsX; ++ix) {
            const float u{static_cast<float>(ix) / static_cast<float>(kStreamSegsX)};
            const float wx{std::lerp(-64.0f, -27.5f, u)};
            const float wz{sim::TributaryCenterZ(wx) + offZ};
            const float centerH{terrain.HeightAt(wx, sim::TributaryCenterZ(wx))};
            const float waterY{std::max(sim::TerrainWorld::kWaterLevel, centerH + 0.28f)};
            const float bedDepth{std::max(0.0f, (waterY - terrain.HeightAt(wx, wz)) * edgeFactor)};
            const float dzdx{sim::TributaryCenterZ(wx + 0.5f) - sim::TributaryCenterZ(wx - 0.5f)};
            const glm::vec2 flow{glm::normalize(glm::vec2{1.0f, dzdx})};
            const float slope{terrain.HeightAt(wx - 0.5f, sim::TributaryCenterZ(wx - 0.5f)) -
                              terrain.HeightAt(wx + 0.5f, sim::TributaryCenterZ(wx + 0.5f))};
            const float cascade{std::clamp(slope * 1.4f, 0.0f, 1.0f)};
            bgl::core::Vertex vert{};
            vert.position = {wx, waterY, wz};
            vert.normal = {0.0f, 1.0f, 0.0f};
            vert.tangent = {bedDepth, flow.x, flow.y, cascade};
            vert.uv = {u, v};
            verts.push_back(vert);
        }
    }
    constexpr int kStreamStride{kStreamSegsX + 1};
    for (int iz{0}; iz < kStreamSegsZ; ++iz) {
        for (int ix{0}; ix < kStreamSegsX; ++ix) {
            const uint32_t i00{streamBaseVert + static_cast<uint32_t>(iz * kStreamStride + ix)};
            const uint32_t i10{i00 + 1u};
            const uint32_t i01{i00 + static_cast<uint32_t>(kStreamStride)};
            const uint32_t i11{i01 + 1u};
            indices.push_back(i00);
            indices.push_back(i01);
            indices.push_back(i10);
            indices.push_back(i10);
            indices.push_back(i01);
            indices.push_back(i11);
        }
    }
    indexCount_ = static_cast<uint32_t>(indices.size());

    auto vb{device_->CreateBuffer({
        .label = "WaterVB",
        .size = verts.size() * sizeof(bgl::core::Vertex),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto ib{device_->CreateBuffer({
        .label = "WaterIB",
        .size = indices.size() * sizeof(uint32_t),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!vb || !ib) {
        return std::unexpected("Failed to allocate WaterPass vertex/index buffers");
    }
    vertexBuffer_ = std::move(*vb);
    indexBuffer_ = std::move(*ib);
    device_->WriteBuffer(vertexBuffer_.Get(), std::span<const bgl::core::Vertex>{verts});
    device_->WriteBuffer(indexBuffer_.Get(), std::span<const uint32_t>{indices});

    bounds_ = bgl::core::AABB{};
    for (const auto& v : verts) {
        bounds_.Expand(v.position);
    }

    BGL_LOG_INFO("WaterPass initialized ({} creek indices).", indexCount_);
    return {};
}

void WaterPass::SetEnvironmentCubemap(bgl::rhi::TextureViewHandle envView, bgl::rhi::SamplerHandle sampler) {
    envView_ = envView;
    envSampler_ = sampler;
    if (!device_ || !device_->IsValid() || !bgl_ || !uniformBuffer_ || !envView_ || !envSampler_) {
        return;
    }
    const std::array<bgl::rhi::BindGroupEntry, 3> bgEntries{{
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(WaterUniforms)),
        bgl::rhi::BindGroupEntry::TextureView(1, envView_),
        bgl::rhi::BindGroupEntry::Sampler(2, envSampler_),
    }};
    if (auto bgRes{device_->CreateBindGroup({.label = "WaterBg", .layout = bgl_.Get(), .entries = bgEntries})}; bgRes) {
        bindGroup_ = std::move(*bgRes);
    }
}

void WaterPass::Render(bgl::rhi::RenderPassEncoder& pass, const bgl::gpu::FrameView& frameView, const glm::vec3& sunDir,
                       float rainIntensity, float timeSec) {
    if (!pipeline_ || !bindGroup_ || indexCount_ == 0) {
        return;
    }
    if (bounds_.IsValid() && !bgl::core::Frustum::FromViewProjection(frameView.viewProj).IntersectsAABB(bounds_)) {
        return;
    }

    const WaterUniforms ubo{
        .viewProj = frameView.viewProj,
        .waterParams = {timeSec, sim::TerrainWorld::kWaterLevel, rainIntensity, 0.0f},
        .sunDir = {sunDir.x, sunDir.y, sunDir.z, 0.0f},
        .cameraPos = {frameView.cameraPos.x, frameView.cameraPos.y, frameView.cameraPos.z, 0.0f},
    };
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    pass.SetPipeline(pipeline_.Get());
    pass.SetBindGroup(0, bindGroup_.Get());
    pass.SetVertexBuffer(0, vertexBuffer_.Get());
    pass.SetIndexBuffer(indexBuffer_.Get(), bgl::rhi::IndexFormat::Uint32);
    pass.DrawIndexed(indexCount_);
}

void WaterPass::Shutdown() noexcept {
    indexBuffer_.Reset();
    vertexBuffer_.Reset();
    bindGroup_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    bgl_.Reset();
    shader_.Reset();
    indexCount_ = 0;
    device_ = nullptr;
}

} // namespace medieval::render
