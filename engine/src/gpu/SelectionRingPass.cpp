dur/**
 * @file SelectionRingPass.cpp
 * @brief Implementation of the reusable anti-aliased 3D ground selection ring pass.
 */
#include "gpu/SelectionRingPass.hpp"
#include "gpu/ShaderManager.hpp"
#include <array>
#include <format>
#include <span>

namespace bgl::gpu {

SelectionRingPass::~SelectionRingPass() {
    Shutdown();
}

core::Result<void> SelectionRingPass::Initialize(rhi::Device* device, uint32_t sampleCount) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("SelectionRingPass requires a valid rhi::Device");
    }
    device_ = device;

    auto shaderRes{ShaderManager::Instance().LoadAndCompile(device_, "selection_ring.wgsl", "SelectionRingShader")};
    if (!shaderRes) {
        return std::unexpected(std::format("SelectionRingPass shader failed: {}", shaderRes.error()));
    }
    shader_ = std::move(*shaderRes);

    if (auto uboRes{ubo_.Initialize(device_, "SelectionRingUbo", rhi::ShaderStage::VertexFragment)}; !uboRes) {
        return uboRes;
    }

    auto built{GraphicsPipelineBuilder{}
                   .SetLabel("SelectionRingPipeline")
                   .SetShader(shader_.Get(), "vs_ring", "fs_ring")
                   .AddBindGroupLayout(ubo_.layout.Get())
                   .UseCoreVertexLayout()
                   .SetColorFormat(Context::GetHdrFormat())
                   .SetBlendState(rhi::BlendState::AlphaBlend())
                   .SetDepthFormat(Context::GetDepthFormat())
                   .SetDepthWrite(false)
                   .SetDepthCompare(rhi::CompareOp::LessEqual)
                   .SetCullMode(rhi::CullMode::None)
                   .SetSampleCount(sampleCount)
                   .Build(device_)};
    if (!built) {
        return std::unexpected(built.error());
    }
    pipelineLayout_ = std::move(built->layout);
    pipeline_ = std::move(built->pipeline);

    std::array<core::Vertex, 4> quad{};
    quad[0].position = {-1.0f, 0.0f, -1.0f};
    quad[0].uv = {0.0f, 0.0f};
    quad[1].position = {1.0f, 0.0f, -1.0f};
    quad[1].uv = {1.0f, 0.0f};
    quad[2].position = {-1.0f, 0.0f, 1.0f};
    quad[2].uv = {0.0f, 1.0f};
    quad[3].position = {1.0f, 0.0f, 1.0f};
    quad[3].uv = {1.0f, 1.0f};
    for (auto& v : quad) {
        v.normal = {0.0f, 1.0f, 0.0f};
        v.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
    }
    const std::array<uint32_t, 6> indices{0, 2, 1, 1, 2, 3};

    auto vb{device_->CreateBuffer({
        .label = "SelectionRingVB",
        .size = sizeof(quad),
        .usage = rhi::BufferUsage::Vertex | rhi::BufferUsage::CopyDst,
    })};
    auto ib{device_->CreateBuffer({
        .label = "SelectionRingIB",
        .size = sizeof(indices),
        .usage = rhi::BufferUsage::Index | rhi::BufferUsage::CopyDst,
    })};
    if (!vb || !ib) {
        return std::unexpected("Failed to create SelectionRingPass quad buffers");
    }
    vertexBuffer_ = std::move(*vb);
    indexBuffer_ = std::move(*ib);
    device_->WriteBuffer(vertexBuffer_.Get(), std::span<const core::Vertex>{quad});
    device_->WriteBuffer(indexBuffer_.Get(), std::span<const uint32_t>{indices});
    return {};
}

void SelectionRingPass::RenderRing(rhi::RenderPassEncoder& pass, const FrameView& frameView,
                                   const glm::vec3& centerWorld, float radius, const glm::vec3& rgbColor,
                                   float timeSec) {
    if (!pipeline_ || !device_) {
        return;
    }
    const SelectionRingUniforms data{
        .viewProj = frameView.viewProj,
        .centerRadiusTime = {centerWorld.x, centerWorld.y, centerWorld.z, radius},
        .color = {rgbColor.r, rgbColor.g, rgbColor.b, timeSec},
    };
    ubo_.Update(device_, data);

    pass.SetPipeline(pipeline_.Get());
    pass.SetBindGroup(0, ubo_.group.Get());
    pass.SetVertexBuffer(0, vertexBuffer_.Get());
    pass.SetIndexBuffer(indexBuffer_.Get(), rhi::IndexFormat::Uint32);
    pass.DrawIndexed(6u);
}

void SelectionRingPass::Shutdown() noexcept {
    indexBuffer_.Reset();
    vertexBuffer_.Reset();
    ubo_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    shader_.Reset();
    device_ = nullptr;
}

} // namespace bgl::gpu

