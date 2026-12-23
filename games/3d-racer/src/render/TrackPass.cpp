/**
 * @file TrackPass.cpp
 * @brief RHI implementation for procedural track rendering and barrier shadow casting.
 */
#include "render/TrackPass.hpp"
#include "core/Log.hpp"
#include "gpu/Context.hpp"
#include "render/ShaderLoader.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <span>

namespace racer::render {

TrackPass::~TrackPass() {
    Shutdown();
}

bgl::core::Result<void> TrackPass::Initialize(bgl::rhi::Device* device, bgl::rhi::BindGroupLayoutHandle sceneGlobalsBgl,
                                              uint32_t sampleCount, const sim::TrackSpline& track,
                                              const std::vector<sim::BoostPadDef>& boostPads) {
    Shutdown();
    if (!device || !device->IsValid() || !sceneGlobalsBgl) {
        return std::unexpected("TrackPass requires a valid RHI device and sceneGlobalsBgl");
    }
    device_ = device;

    auto shRes{LoadRacerShader(device_, "track.wgsl", "TrackShader", true)};
    if (!shRes) {
        return std::unexpected(std::format("TrackPass shader failed: {}", shRes.error()));
    }
    shader_ = std::move(*shRes);

    auto shShadowRes{LoadRacerShader(device_, "track_shadow.wgsl", "TrackShadowShader", true)};
    if (!shShadowRes) {
        return std::unexpected(std::format("TrackPass shadow shader failed: {}", shShadowRes.error()));
    }
    shadowShader_ = std::move(*shShadowRes);

    // Main HDR pass (@group(0) = SceneGlobals, @group(1) = TrackUniforms + envSampler)
    const std::array<bgl::rhi::BindGroupLayoutEntry, 2> g1Entries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::VertexFragment, false,
                                                      sizeof(TrackUniforms)),
        bgl::rhi::BindGroupLayoutEntry::Sampler(1, bgl::rhi::ShaderStage::Fragment,
                                                bgl::rhi::SamplerBindingType::Filtering),
    }};
    auto g1BglRes{device_->CreateBindGroupLayout({.label = "TrackGroup1Bgl", .entries = g1Entries})};
    if (!g1BglRes) {
        return std::unexpected(g1BglRes.error());
    }
    group1Bgl_ = std::move(*g1BglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 2> layouts{sceneGlobalsBgl, group1Bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "TrackPipelineLayout", .bindGroupLayouts = layouts})};
    if (!plRes) {
        return std::unexpected(plRes.error());
    }
    pipelineLayout_ = std::move(*plRes);

    const std::array<bgl::rhi::VertexAttribute, 4> attrs{{
        {bgl::rhi::VertexFormat::Float32x3, offsetof(TrackVertex, position), 0},
        {bgl::rhi::VertexFormat::Float32x3, offsetof(TrackVertex, normal), 1},
        {bgl::rhi::VertexFormat::Float32x2, offsetof(TrackVertex, uv), 2},
        {bgl::rhi::VertexFormat::Float32x4, offsetof(TrackVertex, attrs), 3},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(TrackVertex),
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
        .label = "TrackPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_track",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_track",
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
        .label = "TrackUniforms",
        .size = sizeof(TrackUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    auto sampRes{device_->CreateSampler({
        .label = "TrackEnvLinearSampler",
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
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(TrackUniforms)),
        bgl::rhi::BindGroupEntry::Sampler(1, envSampler_.Get()),
    }};
    auto g1BgRes{
        device_->CreateBindGroup({.label = "TrackGroup1Bg", .layout = group1Bgl_.Get(), .entries = g1BgEntries})};
    if (!g1BgRes) {
        return std::unexpected(g1BgRes.error());
    }
    group1Bg_ = std::move(*g1BgRes);

    // Shadow pass (@group(0) = TrackShadowUniforms, NO SceneGlobals!)
    const std::array<bgl::rhi::BindGroupLayoutEntry, 1> shEntries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::Vertex, false,
                                                      sizeof(TrackShadowUniforms)),
    }};
    auto shBglRes{device_->CreateBindGroupLayout({.label = "TrackShadowBgl", .entries = shEntries})};
    if (!shBglRes) {
        return std::unexpected(shBglRes.error());
    }
    shadowBgl_ = std::move(*shBglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 1> shLayouts{shadowBgl_.Get()};
    auto shPlRes{device_->CreatePipelineLayout({.label = "TrackShadowLayout", .bindGroupLayouts = shLayouts})};
    if (!shPlRes) {
        return std::unexpected(shPlRes.error());
    }
    shadowPipelineLayout_ = std::move(*shPlRes);

    const bgl::rhi::DepthStencilState shadowDepth{
        .format = bgl::rhi::Format::Depth32Float,
        .depthWriteEnabled = true,
        .depthCompare = bgl::rhi::CompareOp::LessEqual,
        .depthBias = 2,
        .depthBiasSlopeScale = 2.0f,
    };
    const std::array<bgl::rhi::VertexAttribute, 1> shadowAttrs{{
        {bgl::rhi::VertexFormat::Float32x3, offsetof(TrackVertex, position), 0},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> shadowVbLayouts{{
        {
            .arrayStride = sizeof(TrackVertex),
            .stepMode = bgl::rhi::VertexStepMode::Vertex,
            .attributes = shadowAttrs,
        },
    }};
    auto shPipeRes{device_->CreateRenderPipeline({
        .label = "TrackShadowPipeline",
        .layout = shadowPipelineLayout_.Get(),
        .vertexShader = shadowShader_.Get(),
        .vertexEntry = "vs_track_shadow",
        .vertexBuffers = shadowVbLayouts,
        .fragmentShader = nullptr,
        .fragmentEntry = "",
        .colorTargets = {},
        .depthStencil = shadowDepth,
        .topology = bgl::rhi::Topology::TriangleList,
        .cullMode = bgl::rhi::CullMode::None,
        .sampleCount = 1u,
    })};
    if (!shPipeRes) {
        return std::unexpected(shPipeRes.error());
    }
    shadowPipeline_ = std::move(*shPipeRes);

    auto shUboRes{device_->CreateBuffer({
        .label = "TrackShadowUniforms",
        .size = 4u * 256u,
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!shUboRes) {
        return std::unexpected(shUboRes.error());
    }
    shadowUniformBuffer_ = std::move(*shUboRes);

    for (uint32_t slot{0}; slot < 4u; ++slot) {
        const std::array<bgl::rhi::BindGroupEntry, 1> shBgEntries{{
            bgl::rhi::BindGroupEntry::Buffer(0, shadowUniformBuffer_.Get(), static_cast<uint64_t>(slot) * 256u,
                                             sizeof(TrackShadowUniforms)),
        }};
        auto shBgRes{device_->CreateBindGroup(
            {.label = "TrackShadowBg", .layout = shadowBgl_.Get(), .entries = shBgEntries})};
        if (!shBgRes) {
            return std::unexpected(shBgRes.error());
        }
        shadowBgSlots_[slot] = std::move(*shBgRes);
    }
    shadowUboSlot_ = 0u;

    return RebuildGeometry(track, boostPads);
}

bgl::core::Result<void> TrackPass::RebuildGeometry(const sim::TrackSpline& track,
                                                   const std::vector<sim::BoostPadDef>& boostPads) {
    chunks_.clear();
    if (!device_ || !device_->IsValid() || !track.IsBuilt()) {
        return {};
    }
    nominalWidthM_ = track.EvaluateAtS(0.0f).width;

    const auto cpuChunks{TrackMeshBuilder::Build(track, boostPads)};
    chunks_.reserve(cpuChunks.size());

    for (const auto& c : cpuChunks) {
        if (c.vertices.empty() || c.indices.empty()) {
            continue;
        }
        auto vb{device_->CreateBuffer({
            .label = "TrackChunkVB",
            .size = c.vertices.size() * sizeof(TrackVertex),
            .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
        })};
        auto ib{device_->CreateBuffer({
            .label = "TrackChunkIB",
            .size = c.indices.size() * sizeof(uint32_t),
            .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
        })};
        if (!vb || !ib) {
            return std::unexpected("Failed to allocate TrackChunk GPU buffers");
        }
        device_->WriteBuffer(vb->Get(), std::span<const TrackVertex>{c.vertices});
        device_->WriteBuffer(ib->Get(), std::span<const uint32_t>{c.indices});

        GpuChunk gc{};
        gc.bounds = c.bounds;
        gc.vb = std::move(*vb);
        gc.ib = std::move(*ib);
        gc.indexCount = static_cast<uint32_t>(c.indices.size());

        if (!c.shadowIndices.empty()) {
            auto sib{device_->CreateBuffer({
                .label = "TrackChunkShadowIB",
                .size = c.shadowIndices.size() * sizeof(uint32_t),
                .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
            })};
            if (sib) {
                gc.shadowIb = std::move(*sib);
                gc.shadowIndexCount = static_cast<uint32_t>(c.shadowIndices.size());
                device_->WriteBuffer(gc.shadowIb.Get(), std::span<const uint32_t>{c.shadowIndices});
            }
        }
        chunks_.push_back(std::move(gc));
    }

    BGL_LOG_INFO("TrackPass built {} procedural chunks.", chunks_.size());
    return {};
}

void TrackPass::RenderShadow(bgl::rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj) {
    if (!shadowPipeline_ || !shadowBgSlots_[0] || chunks_.empty()) {
        return;
    }
    const uint32_t slot{shadowUboSlot_++ & 3u};
    const TrackShadowUniforms su{.lightViewProj = lightViewProj};
    device_->WriteBufferValue(shadowUniformBuffer_.Get(), su, static_cast<uint64_t>(slot) * 256u);

    const bgl::core::Frustum frustum{bgl::core::Frustum::FromViewProjection(lightViewProj)};
    shadowPass.SetPipeline(shadowPipeline_.Get());
    shadowPass.SetBindGroup(0, shadowBgSlots_[slot].Get());

    for (const auto& c : chunks_) {
        if (!c.vb || !c.shadowIb || c.shadowIndexCount == 0u) {
            continue;
        }
        if (c.bounds.IsValid() && !frustum.IntersectsAABB(c.bounds)) {
            continue;
        }
        shadowPass.SetVertexBuffer(0, c.vb.Get());
        shadowPass.SetIndexBuffer(c.shadowIb.Get(), bgl::rhi::IndexFormat::Uint32);
        shadowPass.DrawIndexed(c.shadowIndexCount);
    }
}

void TrackPass::Render(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView,
                       bgl::rhi::BindGroupHandle sceneGlobalsBg, const glm::mat4& lightViewProj, float timeSec,
                       bool isNight) {
    if (!pipeline_ || !sceneGlobalsBg || !group1Bg_ || chunks_.empty()) {
        return;
    }
    const TrackUniforms ubo{
        .viewProj = frameView.viewProj,
        .lightViewProj = lightViewProj,
        .params = {timeSec, nominalWidthM_, isNight ? 1.0f : 0.0f, 0.0f},
    };
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    const bgl::core::Frustum frustum{bgl::core::Frustum::FromViewProjection(frameView.viewProj)};
    hdrPass.SetPipeline(pipeline_.Get());
    hdrPass.SetBindGroup(0, sceneGlobalsBg);
    hdrPass.SetBindGroup(1, group1Bg_.Get());

    for (const auto& c : chunks_) {
        if (!c.vb || !c.ib || c.indexCount == 0u) {
            continue;
        }
        if (c.bounds.IsValid() && !frustum.IntersectsAABB(c.bounds)) {
            continue;
        }
        hdrPass.SetVertexBuffer(0, c.vb.Get());
        hdrPass.SetIndexBuffer(c.ib.Get(), bgl::rhi::IndexFormat::Uint32);
        hdrPass.DrawIndexed(c.indexCount);
    }
}

void TrackPass::Shutdown() noexcept {
    chunks_.clear();
    for (auto& bg : shadowBgSlots_) {
        bg.Reset();
    }
    shadowUboSlot_ = 0u;
    shadowUniformBuffer_.Reset();
    shadowPipeline_.Reset();
    shadowPipelineLayout_.Reset();
    shadowBgl_.Reset();
    group1Bg_.Reset();
    envSampler_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    group1Bgl_.Reset();
    shadowShader_.Reset();
    shader_.Reset();
    device_ = nullptr;
}

} // namespace racer::render
