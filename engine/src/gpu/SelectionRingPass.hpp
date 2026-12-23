/**
lau * @file SelectionRingPass.hpp
 * @brief Reusable animated 3D ground selection ring renderer built on `GraphicsPipelineBuilder`.
 */
#ifndef BGL_GPU_SELECTIONRINGPASS_HPP
#define BGL_GPU_SELECTIONRINGPASS_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "gpu/Pipeline.hpp"
#include "gpu/PipelineBuilder.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include <glm/glm.hpp>

namespace bgl::gpu {

struct alignas(16) SelectionRingUniforms {
    glm::mat4 viewProj{1.0f};
    glm::vec4 centerRadiusTime{0.0f}; // xyz = center, w = radius
    glm::vec4 color{1.0f};            // rgb = color, a = timeSec
};
static_assert(sizeof(SelectionRingUniforms) == 96, "SelectionRingUniforms must match selection_ring.wgsl");

/**
 * @class SelectionRingPass
 * @brief Renders an anti-aliased pulsing ground indicator ring during the transparent HDR pass.
 */
class SelectionRingPass {
public:
    SelectionRingPass() = default;
    ~SelectionRingPass();

    SelectionRingPass(const SelectionRingPass&) = delete;
    SelectionRingPass& operator=(const SelectionRingPass&) = delete;

    [[nodiscard]] core::Result<void> Initialize(rhi::Device* device, uint32_t sampleCount);

    void RenderRing(rhi::RenderPassEncoder& pass, const FrameView& frameView, const glm::vec3& centerWorld,
                    float radius, const glm::vec3& rgbColor, float timeSec);

    void Shutdown() noexcept;

private:
    rhi::Device* device_{nullptr};
    OwnedShader shader_{};
    OwnedPipelineLayout pipelineLayout_{};
    OwnedRenderPipeline pipeline_{};
    UniformBindGroup<SelectionRingUniforms> ubo_{};
    OwnedBuffer vertexBuffer_{};
    OwnedBuffer indexBuffer_{};
};

} // namespace bgl::gpu

#endif // BGL_GPU_SELECTIONRINGPASS_HPP

