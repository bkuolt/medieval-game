/**
 * @file Overlay3D.hpp
 * @brief Renders the animated ground selection ring (selection_ring.wgsl) in OnRenderTransparent.
 */
#ifndef MEDIEVAL_RENDER_OVERLAY3D_HPP
#define MEDIEVAL_RENDER_OVERLAY3D_HPP

#include "core/Types.hpp"
#include "gpu/Pipeline.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include <cstdint>
#include <glm/glm.hpp>

namespace medieval::render {

/**
 * @brief GPU uniform block consumed by `selection_ring.wgsl` (16-byte aligned, 96 bytes).
 */
struct alignas(16) RingUniforms {
    glm::mat4 viewProj{1.0f};                           ///< Active camera view-projection matrix.
    glm::vec4 centerRadiusTime{0.0f, 0.0f, 0.0f, 4.0f}; ///< World center XYZ and animation time/radius packing.
    glm::vec4 color{1.0f, 0.82f, 0.35f, 0.0f};          ///< Linear RGB ring tint color.
};
static_assert(sizeof(RingUniforms) == 96, "RingUniforms must be 96 bytes");

/**
 * @class Overlay3D
 * @brief Draws the animated ground selection ring around selected buildings or villagers.
 */
class Overlay3D {
public:
    Overlay3D() = default;
    ~Overlay3D();

    Overlay3D(const Overlay3D&) = delete;
    Overlay3D& operator=(const Overlay3D&) = delete;

    /** @brief Compiles `selection_ring.wgsl` and creates ring quad buffers and pipeline state. */
    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, uint32_t sampleCount);

    /** @brief Draws a pulsing ground ring at `centerWorld` with the specified radius and color. */
    void RenderSelectionRing(bgl::rhi::RenderPassEncoder& pass, const bgl::gpu::FrameView& frameView,
                             const glm::vec3& centerWorld, float radius, const glm::vec3& rgbColor, float timeSec);

    /** @brief Releases all RHI resources owned by this overlay pass. */
    void Shutdown() noexcept;

private:
    bgl::rhi::Device* device_{nullptr};
    bgl::rhi::UniqueShader shader_{};
    bgl::rhi::UniqueBindGroupLayout bgl_{};
    bgl::rhi::UniquePipelineLayout pipelineLayout_{};
    bgl::rhi::UniqueRenderPipeline pipeline_{};
    bgl::rhi::UniqueBuffer uniformBuffer_{};
    bgl::rhi::UniqueBindGroup bindGroup_{};
    bgl::rhi::UniqueBuffer vertexBuffer_{};
    bgl::rhi::UniqueBuffer indexBuffer_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_OVERLAY3D_HPP
