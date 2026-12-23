/**
 * @file SkidmarkPass.cpp
 * @brief Ring-buffer tire skidmark decals with zero per-frame heap allocations.
 */
#include "render/SkidmarkPass.hpp"
#include "gpu/Context.hpp"
#include "render/ShaderLoader.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <vector>

namespace racer::render {

SkidmarkPass::~SkidmarkPass() {
    Shutdown();
}

bgl::core::Result<void> SkidmarkPass::Initialize(bgl::rhi::Device* device, uint32_t sampleCount) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("SkidmarkPass requires a valid RHI device");
    }
    device_ = device;

    auto shRes{LoadRacerShader(device_, "skidmark.wgsl", "SkidmarkShader", true)};
    if (!shRes) {
        return std::unexpected(std::format("SkidmarkPass shader failed: {}", shRes.error()));
    }
    shader_ = std::move(*shRes);

    const std::array<bgl::rhi::BindGroupLayoutEntry, 1> entries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::Vertex, false, sizeof(SkidUniforms)),
    }};
    auto bglRes{device_->CreateBindGroupLayout({.label = "SkidBgl", .entries = entries})};
    if (!bglRes) {
        return std::unexpected(bglRes.error());
    }
    bgl_ = std::move(*bglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 1> layouts{bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "SkidPipelineLayout", .bindGroupLayouts = layouts})};
    if (!plRes) {
        return std::unexpected(plRes.error());
    }
    pipelineLayout_ = std::move(*plRes);

    const std::array<bgl::rhi::VertexAttribute, 3> attrs{{
        {bgl::rhi::VertexFormat::Float32x3, offsetof(SkidVertex, position), 0},
        {bgl::rhi::VertexFormat::Float32x2, offsetof(SkidVertex, uv), 1},
        {bgl::rhi::VertexFormat::Float32, offsetof(SkidVertex, alpha), 2},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(SkidVertex),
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
        .depthBias = -2,
        .depthBiasSlopeScale = -1.0f,
    };

    auto pipeRes{device_->CreateRenderPipeline({
        .label = "SkidmarkPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_skid",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_skid",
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
        .label = "SkidUniforms",
        .size = sizeof(SkidUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    const std::array<bgl::rhi::BindGroupEntry, 1> bgEntries{{
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(SkidUniforms)),
    }};
    auto bgRes{device_->CreateBindGroup({.label = "SkidBg", .layout = bgl_.Get(), .entries = bgEntries})};
    if (!bgRes) {
        return std::unexpected(bgRes.error());
    }
    bindGroup_ = std::move(*bgRes);

    auto vbRes{device_->CreateBuffer({
        .label = "SkidVB",
        .size = static_cast<size_t>(kMaxQuads) * 4u * sizeof(SkidVertex),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto ibRes{device_->CreateBuffer({
        .label = "SkidIB",
        .size = static_cast<size_t>(kMaxQuads) * 6u * sizeof(uint32_t),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!vbRes || !ibRes) {
        return std::unexpected("Failed to allocate SkidmarkPass GPU buffers");
    }
    vb_ = std::move(*vbRes);
    ib_ = std::move(*ibRes);

    std::vector<uint32_t> indices{};
    indices.reserve(static_cast<size_t>(kMaxQuads) * 6u);
    for (uint32_t q{0}; q < kMaxQuads; ++q) {
        const uint32_t b{q * 4u};
        indices.push_back(b + 0u);
        indices.push_back(b + 1u);
        indices.push_back(b + 2u);
        indices.push_back(b + 1u);
        indices.push_back(b + 3u);
        indices.push_back(b + 2u);
    }
    device_->WriteBuffer(ib_.Get(), std::span<const uint32_t>{indices});
    if (auto cvb{device_->CreateBuffer({
            .label = "ContactShadowVB",
            .size = 8u * 4u * sizeof(SkidVertex),
            .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
        })};
        cvb) {
        contactVb_ = std::move(*cvb);
    }
    Clear();
    return {};
}

void SkidmarkPass::EmitWheelTrail(int wheelIdx, const glm::vec3& contactPos, const glm::vec3& rightDir, float alpha,
                                  bool active) {
    if (wheelIdx < 0 || static_cast<size_t>(wheelIdx) >= kMaxTrails || !device_ || !vb_) {
        return;
    }
    const size_t wi{static_cast<size_t>(wheelIdx)};
    if (!active || alpha <= 0.02f) {
        prevValid_[wi] = false;
        return;
    }
    if (!prevValid_[wi]) {
        prevValid_[wi] = true;
        prevPos_[wi] = contactPos;
        prevRight_[wi] = rightDir;
        return;
    }

    const float dist{glm::length(contactPos - prevPos_[wi])};
    if (dist < 0.35f) {
        return;
    }
    if (dist > 8.0f) {
        // Teleported / respawned: break trail cleanly
        prevPos_[wi] = contactPos;
        prevRight_[wi] = rightDir;
        return;
    }

    constexpr float kHalfWidth{0.16f};
    const std::array<SkidVertex, 4> quad{{
        {prevPos_[wi] - prevRight_[wi] * kHalfWidth, {0.0f, 0.0f}, alpha},
        {prevPos_[wi] + prevRight_[wi] * kHalfWidth, {1.0f, 0.0f}, alpha},
        {contactPos - rightDir * kHalfWidth, {0.0f, 1.0f}, alpha},
        {contactPos + rightDir * kHalfWidth, {1.0f, 1.0f}, alpha},
    }};
    pendingOffsets_.push_back(writeCursor_);
    pendingVerts_.insert(pendingVerts_.end(), quad.begin(), quad.end());

    writeCursor_ = (writeCursor_ + 1u) % kMaxQuads;
    activeQuads_ = std::min(kMaxQuads, activeQuads_ + 1u);
    prevPos_[wi] = contactPos;
    prevRight_[wi] = rightDir;
}

void SkidmarkPass::Clear() noexcept {
    writeCursor_ = 0;
    activeQuads_ = 0;
    pendingVerts_.clear();
    pendingOffsets_.clear();
    prevValid_.fill(false);
    prevPos_.fill(glm::vec3{0.0f});
    prevRight_.fill(glm::vec3{1.0f, 0.0f, 0.0f});
}

void SkidmarkPass::Render(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView,
                          std::span<const ContactShadowDesc> contactShadows) {
    if (!pipeline_ || !bindGroup_ || !vb_ || !ib_ || (activeQuads_ == 0u && contactShadows.empty())) {
        return;
    }
    const SkidUniforms ubo{.viewProj = frameView.viewProj};
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    transparentPass.SetPipeline(pipeline_.Get());
    transparentPass.SetBindGroup(0, bindGroup_.Get());

    if (activeQuads_ > 0u) {
        // Perf-8: flush queued skidmark quads in coalesced spans before drawing (1 write per contiguous span)
        if (!pendingOffsets_.empty()) {
            size_t i{0};
            while (i < pendingOffsets_.size()) {
                size_t runEnd{i + 1u};
                while (runEnd < pendingOffsets_.size() &&
                       pendingOffsets_[runEnd] == pendingOffsets_[runEnd - 1u] + 1u) {
                    ++runEnd;
                }
                const uint64_t byteOffset{static_cast<uint64_t>(pendingOffsets_[i]) * 4u * sizeof(SkidVertex)};
                device_->WriteBuffer(vb_.Get(),
                                     std::span<const SkidVertex>{pendingVerts_.data() + i * 4u, (runEnd - i) * 4u},
                                     byteOffset);
                i = runEnd;
            }
            pendingOffsets_.clear();
            pendingVerts_.clear();
        }
        transparentPass.SetVertexBuffer(0, vb_.Get());
        transparentPass.SetIndexBuffer(ib_.Get(), bgl::rhi::IndexFormat::Uint32);
        transparentPass.DrawIndexed(activeQuads_ * 6u);
    }

    // Beta-11: soft oval contact AO decals grounding all active vehicles onto the road surface
    if (contactVb_ && !contactShadows.empty()) {
        std::array<SkidVertex, 32> cVerts{};
        uint32_t qCount{0u};
        for (const auto& cs : contactShadows) {
            if (qCount >= 8u) break;
            const float fade{std::clamp(1.0f - cs.heightAboveGroundM * 0.25f, 0.15f, 1.0f)};
            const float alpha{0.62f * fade};
            const glm::vec3 fwd{std::sin(cs.yawRad), 0.0f, -std::cos(cs.yawRad)};
            const glm::vec3 right{std::cos(cs.yawRad), 0.0f, std::sin(cs.yawRad)};
            const float hw{1.32f * (1.0f + cs.heightAboveGroundM * 0.12f)};
            const float hl{2.65f * (1.0f + cs.heightAboveGroundM * 0.10f)};
            const glm::vec3 center{cs.worldPos.x, cs.groundY + 0.022f, cs.worldPos.z};
            const size_t base{static_cast<size_t>(qCount) * 4u};
            cVerts[base + 0u] = SkidVertex{.position = center - right * hw - fwd * hl, .uv = {0.0f, -1.5f}, .alpha = alpha};
            cVerts[base + 1u] = SkidVertex{.position = center + right * hw - fwd * hl, .uv = {1.0f, -1.5f}, .alpha = alpha};
            cVerts[base + 2u] = SkidVertex{.position = center - right * hw + fwd * hl, .uv = {0.0f, -0.5f}, .alpha = alpha};
            cVerts[base + 3u] = SkidVertex{.position = center + right * hw + fwd * hl, .uv = {1.0f, -0.5f}, .alpha = alpha};
            ++qCount;
        }
        if (qCount > 0u) {
            device_->WriteBuffer(contactVb_.Get(), std::span<const SkidVertex>{cVerts.data(), qCount * 4u});
            transparentPass.SetVertexBuffer(0, contactVb_.Get());
            transparentPass.SetIndexBuffer(ib_.Get(), bgl::rhi::IndexFormat::Uint32);
            transparentPass.DrawIndexed(qCount * 6u);
        }
    }
}

void SkidmarkPass::Shutdown() noexcept {
    contactVb_.Reset();
    ib_.Reset();
    vb_.Reset();
    bindGroup_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    bgl_.Reset();
    shader_.Reset();
    device_ = nullptr;
    Clear();
}

} // namespace racer::render
