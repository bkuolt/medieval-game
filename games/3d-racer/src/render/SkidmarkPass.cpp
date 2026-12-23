/**
 * @file SkidmarkPass.cpp
 * @brief Delegates tire skidmark trails to `bgl::gpu::RibbonTrailPass` and draws oval contact AO decals.
 */
#include "render/SkidmarkPass.hpp"
#include "gpu/Context.hpp"
#include "gpu/ShaderManager.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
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

    const bgl::gpu::RibbonTrailConfig trailCfg{
        .maxQuads = kMaxQuads,
        .maxTrails = static_cast<uint32_t>(kMaxTrails),
        .widthM = 0.32f,
        .minSegmentDistM = 0.35f,
        .maxSegmentDistM = 8.0f,
        .baseColor = {0.06f, 0.06f, 0.07f, 0.90f},
        .depthBias = -2,
        .depthBiasSlopeScale = -1.0f,
        .additiveBlend = false,
    };
    if (auto res{trails_.Initialize(device_, sampleCount, trailCfg)}; !res) {
        return res;
    }

    auto shRes{bgl::gpu::ShaderManager::Instance().LoadAndCompile(device_, "skidmark.wgsl", "SkidContactShader", true)};
    if (!shRes) {
        return std::unexpected(std::format("SkidmarkPass contact shader failed: {}", shRes.error()));
    }
    contactShader_ = std::move(*shRes);

    if (auto uboRes{contactUbo_.Initialize(device_, "SkidContactUbo", bgl::rhi::ShaderStage::Vertex)}; !uboRes) {
        return uboRes;
    }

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

    auto built{bgl::gpu::GraphicsPipelineBuilder{}
                   .SetLabel("SkidContactPipeline")
                   .SetShader(contactShader_.Get(), "vs_skid", "fs_skid")
                   .AddBindGroupLayout(contactUbo_.layout.Get())
                   .SetVertexLayouts(vbLayouts)
                   .SetColorFormat(bgl::gpu::Context::GetHdrFormat())
                   .SetBlendState(bgl::rhi::BlendState::AlphaBlend())
                   .SetDepthFormat(bgl::gpu::Context::GetDepthFormat())
                   .SetDepthWrite(false)
                   .SetDepthCompare(bgl::rhi::CompareOp::LessEqual)
                   .SetDepthBias(-2, -1.0f)
                   .SetCullMode(bgl::rhi::CullMode::None)
                   .SetSampleCount(sampleCount)
                   .Build(device_)};
    if (!built) {
        return std::unexpected(built.error());
    }
    contactPipelineLayout_ = std::move(built->layout);
    contactPipeline_ = std::move(built->pipeline);

    auto cvb{device_->CreateBuffer({
        .label = "ContactShadowVB",
        .size = 8u * 4u * sizeof(SkidVertex),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto cib{device_->CreateBuffer({
        .label = "ContactShadowIB",
        .size = 8u * 6u * sizeof(uint32_t),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!cvb || !cib) {
        return std::unexpected("Failed to allocate SkidmarkPass contact shadow buffers");
    }
    contactVb_ = std::move(*cvb);
    contactIb_ = std::move(*cib);

    std::vector<uint32_t> indices{};
    indices.reserve(8u * 6u);
    for (uint32_t q{0}; q < 8u; ++q) {
        const uint32_t b{q * 4u};
        indices.insert(indices.end(), {b, b + 1u, b + 2u, b + 1u, b + 3u, b + 2u});
    }
    device_->WriteBuffer(contactIb_.Get(), std::span<const uint32_t>{indices});
    return {};
}

void SkidmarkPass::EmitWheelTrail(int wheelIdx, const glm::vec3& contactPos, const glm::vec3& rightDir, float alpha,
                                  bool active) {
    if (wheelIdx < 0 || static_cast<size_t>(wheelIdx) >= kMaxTrails) {
        return;
    }
    trails_.EmitSegment(static_cast<uint32_t>(wheelIdx), contactPos, rightDir, alpha, active);
}

void SkidmarkPass::Clear() noexcept {
    trails_.Clear();
}

void SkidmarkPass::Render(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView,
                          std::span<const ContactShadowDesc> contactShadows) {
    trails_.Render(transparentPass, frameView);

    if (!contactPipeline_ || !contactVb_ || !contactIb_ || !device_ || contactShadows.empty()) {
        return;
    }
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
        contactUbo_.Update(device_, SkidUniforms{.viewProj = frameView.viewProj});
        device_->WriteBuffer(contactVb_.Get(), std::span<const SkidVertex>{cVerts.data(), qCount * 4u});
        transparentPass.SetPipeline(contactPipeline_.Get());
        transparentPass.SetBindGroup(0, contactUbo_.group.Get());
        transparentPass.SetVertexBuffer(0, contactVb_.Get());
        transparentPass.SetIndexBuffer(contactIb_.Get(), bgl::rhi::IndexFormat::Uint32);
        transparentPass.DrawIndexed(qCount * 6u);
    }
}

void SkidmarkPass::Shutdown() noexcept {
    contactIb_.Reset();
    contactVb_.Reset();
    contactUbo_.Reset();
    contactPipeline_.Reset();
    contactPipelineLayout_.Reset();
    contactShader_.Reset();
    trails_.Shutdown();
    device_ = nullptr;
}

} // namespace racer::render
