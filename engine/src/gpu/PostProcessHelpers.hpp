/**
 * @file PostProcessHelpers.hpp
 * @brief Internal shared uniform structs and pass helpers for PostProcessPass translation units.
 */
#ifndef BGL_GPU_POSTPROCESSHELPERS_HPP
#define BGL_GPU_POSTPROCESSHELPERS_HPP

#include "gpu/Handle.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>
#include <string_view>

namespace bgl::gpu::detail {

inline constexpr uint32_t kPostUniformSlotStride{256u}; ///< Dynamic uniform ring slot stride in bytes.
inline constexpr uint32_t kMaxBloomUniformSlots{12u};   ///< Maximum bloom downsample/upsample slots per frame.

/** @brief Uniform parameters for `depth_linearize.wgsl`. */
struct alignas(16) DepthLinearizeUniformData {
    glm::mat4 invProj{1.0f};                          ///< Inverse camera projection matrix.
    glm::vec4 params{0.05f, 500.0f, 1280.0f, 720.0f}; ///< Near plane, far plane, width, height.
};

/** @brief Uniform parameters for `gtao.wgsl` and `gtao_blur.wgsl`. */
struct alignas(16) GtaoUniformData {
    glm::mat4 invProj{1.0f};                              ///< Inverse camera projection matrix.
    glm::vec4 params{0.02f, 0.75f, 0.005f, 2.0f};         ///< Radius, intensity, bias, falloff.
    glm::vec4 texelInfo{1280.0f, 720.0f, 640.0f, 360.0f}; ///< Full-res and half-res dimensions.
};

/** @brief Uniform parameters for `bloom.wgsl` downsample/upsample passes. */
struct alignas(16) BloomUniformData {
    glm::vec4 params0{0.0f}; ///< Threshold, soft knee, scatter, and pass flags.
    glm::vec4 params1{0.0f}; ///< Inverse texel dimensions and filter radius.
};

/** @brief Uniform parameters for `auto_exposure.wgsl`. */
struct alignas(16) AutoExposureUniformData {
    glm::vec4 params{0.016f, 2.5f, 0.25f, 4.0f};  ///< Delta time, adaptation speed, min EV, max EV.
    glm::vec4 keyParams{0.24f, 0.0f, 1.0f, 0.0f}; ///< Target key luminance and enable flags.
};

/** @brief Uniform parameters for `fxaa.wgsl`. */
struct alignas(16) FxaaUniformData {
    glm::vec4 invScreenSize{1.0f / 1280.0f, 1.0f / 720.0f, 0.75f, 0.125f}; ///< Inv viewport XY, subpix, edgeThreshold.
    glm::vec4 flags{0.0f, 0.0312f, 1.0f, 0.0f};                            ///< sRGB flag, edgeThresholdMin, enabled.
};

/** @brief Returns `true` when `fmt` performs hardware linear-to-sRGB encoding on write. */
[[nodiscard]] inline bool IsSrgbSwapchainFormat(rhi::Format fmt) noexcept {
    return fmt == rhi::Format::BGRA8UnormSrgb || fmt == rhi::Format::RGBA8UnormSrgb;
}

/** @brief Builds the 3-entry bind group (`uniform`, `sampler`, `sourceView`) for a single bloom pass. */
[[nodiscard]] inline BindGroupHandle CreateBloomPassBindGroup(rhi::Device* device, rhi::BindGroupLayoutHandle bgl,
                                                              rhi::BufferHandle uniformBuffer,
                                                              rhi::SamplerHandle linearSampler,
                                                              rhi::TextureViewHandle sourceView) {
    if (!device || !device->IsValid() || !bgl || !uniformBuffer || !linearSampler || !sourceView) {
        return {};
    }
    const std::array<rhi::BindGroupEntry, 3> be{
        rhi::BindGroupEntry::Buffer(0, uniformBuffer, 0, sizeof(BloomUniformData)),
        rhi::BindGroupEntry::Sampler(1, linearSampler),
        rhi::BindGroupEntry::TextureView(2, sourceView),
    };
    if (auto res{device->CreateBindGroup({.layout = bgl, .entries = be})}; res) {
        return std::move(*res);
    }
    return {};
}

/** @brief Records a fullscreen-triangle render pass (`Draw(3, 1, 0, 0)`) with optional dynamic offset. */
inline void DrawFullscreenPass(rhi::CommandEncoder& encoder, rhi::TextureViewHandle targetView,
                               rhi::RenderPipelineHandle pipeline, rhi::BindGroupHandle bindGroup,
                               std::string_view label, bool loadExisting = false, const uint32_t* dynOffset = nullptr) {
    if (!targetView || !pipeline || !bindGroup) {
        return;
    }
    const std::array<rhi::RenderPassColorAttachment, 1> colorAtts{{
        {
            .view = targetView,
            .loadOp = loadExisting ? rhi::LoadOp::Load : rhi::LoadOp::Clear,
            .storeOp = rhi::StoreOp::Store,
            .clearValue = {0.0, 0.0, 0.0, 1.0},
        },
    }};
    auto pass{encoder.BeginRenderPass({
        .label = label,
        .colorAttachments = colorAtts,
    })};
    pass.SetPipeline(pipeline);
    if (dynOffset) {
        pass.SetBindGroup(0, bindGroup, std::span<const uint32_t, 1>{dynOffset, 1});
    } else {
        pass.SetBindGroup(0, bindGroup);
    }
    pass.Draw(3, 1, 0, 0);
    pass.End();
}

} // namespace bgl::gpu::detail

#endif // BGL_GPU_POSTPROCESSHELPERS_HPP
