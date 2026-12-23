/**
 * @file RibbonTrailPass.hpp
 * @brief Configurable ring-buffered 3D ground ribbon/trail pass (skidmarks, footprints, tracks).
 */
#ifndef BGL_GPU_RIBBONTRAILPASS_HPP
#define BGL_GPU_RIBBONTRAILPASS_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "gpu/Pipeline.hpp"
#include "gpu/PipelineBuilder.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace bgl::gpu {

/**
 * @struct RibbonTrailConfig
 * @brief Geometry, coloring, and depth-bias settings for `RibbonTrailPass`.
 */
struct RibbonTrailConfig {
    uint32_t maxQuads{8192};
    uint32_t maxTrails{16};
    float widthM{0.32f};
    float minSegmentDistM{0.35f};
    float maxSegmentDistM{8.0f};
    glm::vec4 baseColor{0.06f, 0.06f, 0.07f, 0.90f};
    int32_t depthBias{-2};
    float depthBiasSlopeScale{-1.0f};
    bool additiveBlend{false};
};

struct RibbonVertex {
    glm::vec3 position{0.0f};
    glm::vec2 uv{0.0f};
    float alpha{0.0f};
};
static_assert(sizeof(RibbonVertex) == 24, "RibbonVertex must be 24 bytes");

struct alignas(16) RibbonUniforms {
    glm::mat4 viewProj{1.0f};
    glm::vec4 baseColor{0.06f, 0.06f, 0.07f, 0.90f};
};
static_assert(sizeof(RibbonUniforms) == 80, "RibbonUniforms must match ribbon_trail.wgsl");

/**
 * @class RibbonTrailPass
 * @brief Zero-steady-state-allocation ring-buffered ribbon trail renderer with coalesced span GPU uploads.
 */
class RibbonTrailPass {
public:
    RibbonTrailPass() = default;
    ~RibbonTrailPass();

    RibbonTrailPass(const RibbonTrailPass&) = delete;
    RibbonTrailPass& operator=(const RibbonTrailPass&) = delete;

    [[nodiscard]] core::Result<void> Initialize(rhi::Device* device, uint32_t sampleCount,
                                                const RibbonTrailConfig& cfg = {});

    void EmitSegment(uint32_t trailIdx, const glm::vec3& contactPos, const glm::vec3& rightDir, float alpha,
                     bool active);
    void Clear() noexcept;
    void Render(rhi::RenderPassEncoder& transparentPass, const FrameView& frameView);
    void Shutdown() noexcept;

    [[nodiscard]] uint32_t ActiveQuadCount() const noexcept { return activeQuads_; }

private:
    rhi::Device* device_{nullptr};
    RibbonTrailConfig cfg_{};
    OwnedShader shader_{};
    OwnedPipelineLayout pipelineLayout_{};
    OwnedRenderPipeline pipeline_{};
    UniformBindGroup<RibbonUniforms> ubo_{};
    OwnedBuffer vb_{};
    OwnedBuffer ib_{};

    uint32_t writeCursor_{0};
    uint32_t activeQuads_{0};
    std::vector<RibbonVertex> pendingVerts_{};
    std::vector<uint32_t> pendingOffsets_{};
    std::vector<bool> prevValid_{};
    std::vector<glm::vec3> prevPos_{};
    std::vector<glm::vec3> prevRight_{};
};

} // namespace bgl::gpu

#endif // BGL_GPU_RIBBONTRAILPASS_HPP

