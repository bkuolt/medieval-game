/**
, sod * @file PipelineBuilder.cpp
 * @brief Implementation of core vertex layout metadata and `GraphicsPipelineBuilder`.
 */
#include "gpu/PipelineBuilder.hpp"
#include <algorithm>
#include <format>

namespace bgl::gpu {

namespace {

constexpr std::array<rhi::VertexAttribute, 4> kCoreVertexAttrs{{
    {rhi::VertexFormat::Float32x3, offsetof(core::Vertex, position), 0},
    {rhi::VertexFormat::Float32x3, offsetof(core::Vertex, normal), 1},
    {rhi::VertexFormat::Float32x4, offsetof(core::Vertex, tangent), 2},
    {rhi::VertexFormat::Float32x2, offsetof(core::Vertex, uv), 3},
}};

} // namespace

std::span<const rhi::VertexAttribute> CoreVertexAttributes() noexcept {
    return kCoreVertexAttrs;
}

rhi::VertexBufferLayout CoreVertexBufferLayout() noexcept {
    return rhi::VertexBufferLayout{
        .arrayStride = sizeof(core::Vertex),
        .stepMode = rhi::VertexStepMode::Vertex,
        .attributes = kCoreVertexAttrs,
    };
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetLabel(std::string_view label) noexcept {
    label_ = label;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetShader(rhi::ShaderHandle shader, std::string_view vsEntry,
                                                            std::string_view fsEntry) noexcept {
    shader_ = shader;
    vsEntry_ = vsEntry;
    fsEntry_ = fsEntry;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::AddBindGroupLayout(rhi::BindGroupLayoutHandle layout) {
    bindGroupLayouts_.push_back(layout);
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetVertexLayouts(std::span<const rhi::VertexBufferLayout> layouts) {
    vertexLayouts_.assign(layouts.begin(), layouts.end());
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::UseCoreVertexLayout() {
    vertexLayouts_.assign(1u, CoreVertexBufferLayout());
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetColorFormat(rhi::Format format) noexcept {
    hasColorTarget_ = true;
    colorFormat_ = format;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetDepthOnly() noexcept {
    hasColorTarget_ = false;
    fsEntry_ = {};
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetBlendState(std::optional<rhi::BlendState> blend) noexcept {
    blend_ = blend;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetWriteMask(rhi::ColorWriteMask mask) noexcept {
    writeMask_ = mask;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetSampleCount(uint32_t sampleCount) noexcept {
    sampleCount_ = std::max(1u, sampleCount);
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetDepthFormat(rhi::Format format) noexcept {
    hasDepth_ = true;
    depthState_.format = format;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::DisableDepth() noexcept {
    hasDepth_ = false;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetDepthWrite(bool enabled) noexcept {
    hasDepth_ = true;
    depthState_.depthWriteEnabled = enabled;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetDepthCompare(rhi::CompareOp compare) noexcept {
    hasDepth_ = true;
    depthState_.depthCompare = compare;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetDepthBias(int32_t bias, float slopeScale, float clamp) noexcept {
    hasDepth_ = true;
    depthState_.depthBias = bias;
    depthState_.depthBiasSlopeScale = slopeScale;
    depthState_.depthBiasClamp = clamp;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetCullMode(rhi::CullMode mode) noexcept {
    cullMode_ = mode;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetFrontFace(rhi::FrontFace frontFace) noexcept {
    frontFace_ = frontFace;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::SetTopology(rhi::Topology topology) noexcept {
    topology_ = topology;
    return *this;
}

core::Result<BuiltGraphicsPipeline> GraphicsPipelineBuilder::Build(rhi::Device* device) const {
    if (!device || !device->IsValid()) {
        return std::unexpected("GraphicsPipelineBuilder requires a valid rhi::Device");
    }
    if (!shader_.IsValid()) {
        return std::unexpected(std::format("GraphicsPipelineBuilder '{}' missing valid shader", label_));
    }

    auto plRes{device->CreatePipelineLayout({
        .label = label_,
        .bindGroupLayouts = bindGroupLayouts_,
    })};
    if (!plRes) {
        return std::unexpected(std::format("PipelineLayout '{}' failed: {}", label_, plRes.error()));
    }

    std::array<rhi::ColorTargetState, 1> colorTargets{{
        {
            .format = colorFormat_,
            .blend = blend_,
            .writeMask = writeMask_,
        },
    }};

    const std::span<const rhi::ColorTargetState> colorSpan =
        hasColorTarget_ ? std::span<const rhi::ColorTargetState>{colorTargets}
                        : std::span<const rhi::ColorTargetState>{};

    const std::optional<rhi::DepthStencilState> depthOpt =
        hasDepth_ ? std::optional<rhi::DepthStencilState>{depthState_} : std::nullopt;

    auto pipeRes{device->CreateRenderPipeline({
        .label = label_,
        .layout = plRes->Get(),
        .vertexShader = shader_,
        .vertexEntry = vsEntry_,
        .vertexBuffers = vertexLayouts_,
        .fragmentShader = fsEntry_.empty() ? rhi::ShaderHandle{} : shader_,
        .fragmentEntry = fsEntry_,
        .colorTargets = colorSpan,
        .depthStencil = depthOpt,
        .topology = topology_,
        .frontFace = frontFace_,
        .cullMode = cullMode_,
        .sampleCount = sampleCount_,
    })};
    if (!pipeRes) {
        return std::unexpected(std::format("RenderPipeline '{}' failed: {}", label_, pipeRes.error()));
    }

    return BuiltGraphicsPipeline{
        .layout = std::move(*plRes),
        .pipeline = std::move(*pipeRes),
    };
}

} // namespace bgl::gpu

