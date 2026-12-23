/**
 * @file RibbonTrailPass.cpp
 * @brief Implementation of ring-buffered ribbon trails with coalesced contiguous GPU buffer flushes.
 */
#include "gpu/RibbonTrailPass.hpp"
#include "gpu/ShaderManager.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <span>

namespace bgl::gpu {

RibbonTrailPass::~RibbonTrailPass() {
    Shutdown();
}

core::Result<void> RibbonTrailPass::Initialize(rhi::Device* device, uint32_t sampleCount,
                                               const RibbonTrailConfig& cfg) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("RibbonTrailPass requires a valid rhi::Device");
    }
    if (cfg.maxQuads == 0u || cfg.maxTrails == 0u) {
        return std::unexpected("RibbonTrailPass requires maxQuads > 0 and maxTrails > 0");
    }
    device_ = device;
    cfg_ = cfg;

    auto shRes{ShaderManager::Instance().LoadAndCompile(device_, "ribbon_trail.wgsl", "RibbonTrailShader", true)};
    if (!shRes) {
        return std::unexpected(std::format("RibbonTrailPass shader failed: {}", shRes.error()));
    }
    shader_ = std::move(*shRes);

    if (auto uboRes{ubo_.Initialize(device_, "RibbonTrailUbo", rhi::ShaderStage::VertexFragment)}; !uboRes) {
        return uboRes;
    }

    const std::array<rhi::VertexAttribute, 3> attrs{{
        {rhi::VertexFormat::Float32x3, offsetof(RibbonVertex, position), 0},
        {rhi::VertexFormat::Float32x2, offsetof(RibbonVertex, uv), 1},
        {rhi::VertexFormat::Float32, offsetof(RibbonVertex, alpha), 2},
    }};
    const std::array<rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(RibbonVertex),
            .stepMode = rhi::VertexStepMode::Vertex,
            .attributes = attrs,
        },
    }};

    const rhi::BlendState blend = cfg_.additiveBlend ? rhi::BlendState::Additive() : rhi::BlendState::AlphaBlend();

    auto built{GraphicsPipelineBuilder{}
                   .SetLabel("RibbonTrailPipeline")
                   .SetShader(shader_.Get(), "vs_ribbon", "fs_ribbon")
                   .AddBindGroupLayout(ubo_.layout.Get())
                   .SetVertexLayouts(vbLayouts)
                   .SetColorFormat(Context::GetHdrFormat())
                   .SetBlendState(blend)
                   .SetDepthFormat(Context::GetDepthFormat())
                   .SetDepthWrite(false)
                   .SetDepthCompare(rhi::CompareOp::LessEqual)
                   .SetDepthBias(cfg_.depthBias, cfg_.depthBiasSlopeScale)
                   .SetCullMode(rhi::CullMode::None)
                   .SetSampleCount(sampleCount)
                   .Build(device_)};
    if (!built) {
        return std::unexpected(built.error());
    }
    pipelineLayout_ = std::move(built->layout);
    pipeline_ = std::move(built->pipeline);

    auto vbRes{device_->CreateBuffer({
        .label = "RibbonTrailVB",
        .size = static_cast<uint64_t>(cfg_.maxQuads) * 4u * sizeof(RibbonVertex),
        .usage = rhi::BufferUsage::Vertex | rhi::BufferUsage::CopyDst,
    })};
    auto ibRes{device_->CreateBuffer({
        .label = "RibbonTrailIB",
        .size = static_cast<uint64_t>(cfg_.maxQuads) * 6u * sizeof(uint32_t),
        .usage = rhi::BufferUsage::Index | rhi::BufferUsage::CopyDst,
    })};
    if (!vbRes || !ibRes) {
        return std::unexpected("Failed to allocate RibbonTrailPass GPU buffers");
    }
    vb_ = std::move(*vbRes);
    ib_ = std::move(*ibRes);

    std::vector<uint32_t> indices{};
    indices.reserve(static_cast<size_t>(cfg_.maxQuads) * 6u);
    for (uint32_t q{0}; q < cfg_.maxQuads; ++q) {
        const uint32_t b{q * 4u};
        indices.push_back(b + 0u);
        indices.push_back(b + 1u);
        indices.push_back(b + 2u);
        indices.push_back(b + 1u);
        indices.push_back(b + 3u);
        indices.push_back(b + 2u);
    }
    device_->WriteBuffer(ib_.Get(), std::span<const uint32_t>{indices});

    prevValid_.assign(cfg_.maxTrails, false);
    prevPos_.assign(cfg_.maxTrails, glm::vec3{0.0f});
    prevRight_.assign(cfg_.maxTrails, glm::vec3{1.0f, 0.0f, 0.0f});
    pendingVerts_.reserve(256u);
    pendingOffsets_.reserve(64u);
    Clear();
    return {};
}

void RibbonTrailPass::EmitSegment(uint32_t trailIdx, const glm::vec3& contactPos, const glm::vec3& rightDir,
                                  float alpha, bool active) {
    if (trailIdx >= cfg_.maxTrails || !device_ || !vb_) {
        return;
    }
    if (!active || alpha <= 0.02f) {
        prevValid_[trailIdx] = false;
        return;
    }
    if (!prevValid_[trailIdx]) {
        prevValid_[trailIdx] = true;
        prevPos_[trailIdx] = contactPos;
        prevRight_[trailIdx] = rightDir;
        return;
    }

    const float dist{glm::length(contactPos - prevPos_[trailIdx])};
    if (dist < cfg_.minSegmentDistM) {
        return;
    }
    if (dist > cfg_.maxSegmentDistM) {
        prevPos_[trailIdx] = contactPos;
        prevRight_[trailIdx] = rightDir;
        return;
    }

    const float halfW{cfg_.widthM * 0.5f};
    const std::array<RibbonVertex, 4> quad{{
        {prevPos_[trailIdx] - prevRight_[trailIdx] * halfW, {0.0f, 0.0f}, alpha},
        {prevPos_[trailIdx] + prevRight_[trailIdx] * halfW, {1.0f, 0.0f}, alpha},
        {contactPos - rightDir * halfW, {0.0f, 1.0f}, alpha},
        {contactPos + rightDir * halfW, {1.0f, 1.0f}, alpha},
    }};
    pendingOffsets_.push_back(writeCursor_);
    pendingVerts_.insert(pendingVerts_.end(), quad.begin(), quad.end());

    writeCursor_ = (writeCursor_ + 1u) % cfg_.maxQuads;
    activeQuads_ = std::min(cfg_.maxQuads, activeQuads_ + 1u);
    prevPos_[trailIdx] = contactPos;
    prevRight_[trailIdx] = rightDir;
}

void RibbonTrailPass::Clear() noexcept {
    writeCursor_ = 0u;
    activeQuads_ = 0u;
    pendingVerts_.clear();
    pendingOffsets_.clear();
    std::ranges::fill(prevValid_, false);
    std::ranges::fill(prevPos_, glm::vec3{0.0f});
    std::ranges::fill(prevRight_, glm::vec3{1.0f, 0.0f, 0.0f});
}

void RibbonTrailPass::Render(rhi::RenderPassEncoder& transparentPass, const FrameView& frameView) {
    if (!pipeline_ || !ubo_.group || !vb_ || !ib_ || !device_ || activeQuads_ == 0u) {
        return;
    }
    if (!pendingOffsets_.empty()) {
        size_t i{0u};
        while (i < pendingOffsets_.size()) {
            size_t runEnd{i + 1u};
            while (runEnd < pendingOffsets_.size() && pendingOffsets_[runEnd] == pendingOffsets_[runEnd - 1u] + 1u) {
                ++runEnd;
            }
            const uint64_t byteOffset{static_cast<uint64_t>(pendingOffsets_[i]) * 4u * sizeof(RibbonVertex)};
            device_->WriteBuffer(vb_.Get(),
                                 std::span<const RibbonVertex>{pendingVerts_.data() + i * 4u, (runEnd - i) * 4u},
                                 byteOffset);
            i = runEnd;
        }
        pendingOffsets_.clear();
        pendingVerts_.clear();
    }

    const RibbonUniforms uniforms{
        .viewProj = frameView.viewProj,
        .baseColor = cfg_.baseColor,
    };
    ubo_.Update(device_, uniforms);

    transparentPass.SetPipeline(pipeline_.Get());
    transparentPass.SetBindGroup(0, ubo_.group.Get());
    transparentPass.SetVertexBuffer(0, vb_.Get());
    transparentPass.SetIndexBuffer(ib_.Get(), rhi::IndexFormat::Uint32);
    transparentPass.DrawIndexed(activeQuads_ * 6u);
}

void RibbonTrailPass::Shutdown() noexcept {
    ib_.Reset();
    vb_.Reset();
    ubo_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    shader_.Reset();
    device_ = nullptr;
    Clear();
}

} // namespace bgl::gpu

