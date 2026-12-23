/**
 e * @file PipelineBuilder.hpp
 * @brief Fluent builder for RHI graphics pipelines, core vertex layouts, and uniform bind-group helpers.
 */
#ifndef BGL_GPU_PIPELINEBUILDER_HPP
#define BGL_GPU_PIPELINEBUILDER_HPP

#include "core/Types.hpp"
#include "gpu/Context.hpp"
#include "gpu/Handle.hpp"
#include "rhi/Descriptors.hpp"
#include "rhi/Device.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace bgl::gpu {

/**
 * @brief Returns the canonical 4-attribute vertex input description for `bgl::core::Vertex`.
 */
[[nodiscard]] std::span<const rhi::VertexAttribute> CoreVertexAttributes() noexcept;

/**
 * @brief Returns the canonical vertex buffer layout matching `bgl::core::Vertex` (96-byte stride).
 */
[[nodiscard]] rhi::VertexBufferLayout CoreVertexBufferLayout() noexcept;

/**
 * @struct BuiltGraphicsPipeline
 * @brief Owning pair of pipeline layout and compiled graphics pipeline returned by `GraphicsPipelineBuilder`.
 */
struct BuiltGraphicsPipeline {
    OwnedPipelineLayout layout{};
    OwnedRenderPipeline pipeline{};
};

/**
 * @class GraphicsPipelineBuilder
 * @brief Concise fluent builder encapsulating `PipelineLayout` + `RenderPipeline` creation with engine defaults.
 */
class GraphicsPipelineBuilder {
public:
    GraphicsPipelineBuilder() = default;

    GraphicsPipelineBuilder& SetLabel(std::string_view label) noexcept;
    GraphicsPipelineBuilder& SetShader(rhi::ShaderHandle shader, std::string_view vsEntry = "vs_main",
                                       std::string_view fsEntry = "fs_main") noexcept;
    GraphicsPipelineBuilder& AddBindGroupLayout(rhi::BindGroupLayoutHandle layout);
    GraphicsPipelineBuilder& SetVertexLayouts(std::span<const rhi::VertexBufferLayout> layouts);
    GraphicsPipelineBuilder& UseCoreVertexLayout();
    GraphicsPipelineBuilder& SetColorFormat(rhi::Format format) noexcept;
    GraphicsPipelineBuilder& SetDepthOnly() noexcept;
    GraphicsPipelineBuilder& SetBlendState(std::optional<rhi::BlendState> blend) noexcept;
    GraphicsPipelineBuilder& SetWriteMask(rhi::ColorWriteMask mask) noexcept;
    GraphicsPipelineBuilder& SetSampleCount(uint32_t sampleCount) noexcept;
    GraphicsPipelineBuilder& SetDepthFormat(rhi::Format format) noexcept;
    GraphicsPipelineBuilder& DisableDepth() noexcept;
    GraphicsPipelineBuilder& SetDepthWrite(bool enabled) noexcept;
    GraphicsPipelineBuilder& SetDepthCompare(rhi::CompareOp compare) noexcept;
    GraphicsPipelineBuilder& SetDepthBias(int32_t bias, float slopeScale = 0.0f, float clamp = 0.0f) noexcept;
    GraphicsPipelineBuilder& SetCullMode(rhi::CullMode mode) noexcept;
    GraphicsPipelineBuilder& SetFrontFace(rhi::FrontFace frontFace) noexcept;
    GraphicsPipelineBuilder& SetTopology(rhi::Topology topology) noexcept;

    [[nodiscard]] core::Result<BuiltGraphicsPipeline> Build(rhi::Device* device) const;

private:
    std::string_view label_{"CustomPipeline"};
    rhi::ShaderHandle shader_{};
    std::string_view vsEntry_{"vs_main"};
    std::string_view fsEntry_{"fs_main"};
    std::vector<rhi::BindGroupLayoutHandle> bindGroupLayouts_{};
    std::vector<rhi::VertexBufferLayout> vertexLayouts_{};
    bool hasColorTarget_{true};
    rhi::Format colorFormat_{Context::GetHdrFormat()};
    std::optional<rhi::BlendState> blend_{};
    rhi::ColorWriteMask writeMask_{rhi::ColorWriteMask::All};
    uint32_t sampleCount_{1};
    bool hasDepth_{true};
    rhi::DepthStencilState depthState_{
        .format = Context::GetDepthFormat(),
        .depthWriteEnabled = true,
        .depthCompare = rhi::CompareOp::Less,
    };
    rhi::CullMode cullMode_{rhi::CullMode::None};
    rhi::FrontFace frontFace_{rhi::FrontFace::CCW};
    rhi::Topology topology_{rhi::Topology::TriangleList};
};

/**
 * @struct UniformBindGroup
 * @brief Owning helper pairing a uniform buffer, bind-group layout, and bind group for a typed POD struct.
 */
template <typename UniformT>
    requires rhi::Device::kIsGpuPod<UniformT>
struct UniformBindGroup {
    OwnedBuffer buffer{};
    OwnedBindGroupLayout layout{};
    OwnedBindGroup group{};

    core::Result<void> Initialize(rhi::Device* device, std::string_view label,
                                  rhi::ShaderStage visibility = rhi::ShaderStage::VertexFragment,
                                  std::span<const rhi::BindGroupLayoutEntry> extraLayoutEntries = {},
                                  std::span<const rhi::BindGroupEntry> extraBindings = {}) {
        Reset();
        if (!device || !device->IsValid()) {
            return std::unexpected("UniformBindGroup requires a valid rhi::Device");
        }

        std::vector<rhi::BindGroupLayoutEntry> layoutEntries{};
        layoutEntries.reserve(1u + extraLayoutEntries.size());
        layoutEntries.push_back(rhi::BindGroupLayoutEntry::UniformBuffer(0u, visibility, false, sizeof(UniformT)));
        layoutEntries.insert(layoutEntries.end(), extraLayoutEntries.begin(), extraLayoutEntries.end());

        auto bglRes{device->CreateBindGroupLayout({.label = label, .entries = layoutEntries})};
        if (!bglRes) {
            return std::unexpected(bglRes.error());
        }

        auto uboRes{device->CreateBuffer({
            .label = label,
            .size = sizeof(UniformT),
            .usage = rhi::BufferUsage::Uniform | rhi::BufferUsage::CopyDst,
        })};
        if (!uboRes) {
            return std::unexpected(uboRes.error());
        }

        std::vector<rhi::BindGroupEntry> bindEntries{};
        bindEntries.reserve(1u + extraBindings.size());
        bindEntries.push_back(rhi::BindGroupEntry::Buffer(0u, uboRes->Get(), 0u, sizeof(UniformT)));
        bindEntries.insert(bindEntries.end(), extraBindings.begin(), extraBindings.end());

        auto bgRes{device->CreateBindGroup({.label = label, .layout = bglRes->Get(), .entries = bindEntries})};
        if (!bgRes) {
            return std::unexpected(bgRes.error());
        }

        layout = std::move(*bglRes);
        buffer = std::move(*uboRes);
        group = std::move(*bgRes);
        return {};
    }

    void Update(rhi::Device* device, const UniformT& value) const noexcept {
        if (device && buffer) {
            device->WriteBufferValue(buffer.Get(), value);
        }
    }

    void Reset() noexcept {
        group.Reset();
        buffer.Reset();
        layout.Reset();
    }
};

} // namespace bgl::gpu

#endif // BGL_GPU_PIPELINEBUILDER_HPP

