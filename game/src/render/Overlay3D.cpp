/**
 * @file Overlay3D.cpp
 * @brief Implementation of the animated 3D ground selection ring pass.
 */
#include "render/Overlay3D.hpp"
#include "core/Log.hpp"
#include "gpu/Context.hpp"
#include "gpu/ShaderManager.hpp"
#include <algorithm>
#include <array>
#include <format>

namespace medieval::render {

Overlay3D::~Overlay3D() {
    Shutdown();
}

bgl::core::Result<void> Overlay3D::Initialize(bgl::rhi::Device* device, uint32_t sampleCount) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("Overlay3D requires a valid RHI device");
    }
    device_ = device;

    auto shaderRes{
        bgl::gpu::ShaderManager::Instance().LoadAndCompile(device_, "selection_ring.wgsl", "SelectionRingShader")};
    if (!shaderRes) {
        return std::unexpected(std::format("Overlay3D shader failed: {}", shaderRes.error()));
    }
    shader_ = std::move(*shaderRes);

    const std::array<bgl::rhi::BindGroupLayoutEntry, 1> entries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::VertexFragment, false,
                                                      sizeof(RingUniforms)),
    }};
    auto bglRes{device_->CreateBindGroupLayout({.label = "RingBgl", .entries = entries})};
    if (!bglRes) {
        return std::unexpected(bglRes.error());
    }
    bgl_ = std::move(*bglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 1> layouts{bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "RingPipelineLayout", .bindGroupLayouts = layouts})};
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
        .label = "SelectionRingPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_ring",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_ring",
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
        .label = "RingUniforms",
        .size = sizeof(RingUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    const std::array<bgl::rhi::BindGroupEntry, 1> bgEntries{{
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(RingUniforms)),
    }};
    auto bgRes{device_->CreateBindGroup({.label = "RingBg", .layout = bgl_.Get(), .entries = bgEntries})};
    if (!bgRes) {
        return std::unexpected(bgRes.error());
    }
    bindGroup_ = std::move(*bgRes);

    std::array<bgl::core::Vertex, 4> quad{};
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
        .label = "RingVB",
        .size = sizeof(quad),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto ib{device_->CreateBuffer({
        .label = "RingIB",
        .size = sizeof(indices),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!vb || !ib) {
        return std::unexpected("Failed to create Overlay3D quad buffers");
    }
    vertexBuffer_ = std::move(*vb);
    indexBuffer_ = std::move(*ib);
    device_->WriteBuffer(vertexBuffer_.Get(), std::span<const bgl::core::Vertex>{quad});
    device_->WriteBuffer(indexBuffer_.Get(), std::span<const uint32_t>{indices});

    BGL_LOG_INFO("Overlay3D initialized.");
    return {};
}

void Overlay3D::RenderSelectionRing(bgl::rhi::RenderPassEncoder& pass,
                                    const bgl::gpu::FrameView& frameView,
                                    const glm::vec3& centerWorld,
                                    float radius,
                                    const glm::vec3& rgbColor,
                                    float timeSec) {
    if (!pipeline_) {
        return;
    }

    const RingUniforms ubo{
        .viewProj = frameView.viewProj,
        .centerRadiusTime = {centerWorld.x, centerWorld.y, centerWorld.z, radius},
        .color = {rgbColor.r, rgbColor.g, rgbColor.b, timeSec},
    };
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    pass.SetPipeline(pipeline_.Get());
    pass.SetBindGroup(0, bindGroup_.Get());
    pass.SetVertexBuffer(0, vertexBuffer_.Get());
    pass.SetIndexBuffer(indexBuffer_.Get(), bgl::rhi::IndexFormat::Uint32);
    pass.DrawIndexed(6);
}

void Overlay3D::Shutdown() noexcept {
    indexBuffer_.Reset();
    vertexBuffer_.Reset();
    bindGroup_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    bgl_.Reset();
    shader_.Reset();
    device_ = nullptr;
}

} // namespace medieval::render
