/**
 * @file AabbRenderer.hpp
 * @brief Batched 3D wireframe bounding box renderer for Scene and Quadtree spatial partitions.
 */
#ifndef BGL_GPU_AABBRENDERER_HPP
#define BGL_GPU_AABBRENDERER_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "scene/Quadtree.hpp"
#include "scene/Scene.hpp"
#include <array>
#include <glm/glm.hpp>
#include <vector>

namespace bgl::gpu {

/** @brief Per-flush uniform block holding the active camera view-projection matrix (64 bytes). */
struct alignas(16) AabbUniforms {
    glm::mat4 viewProj{1.0f}; ///< World-to-clip matrix for wireframe lines.
};

static_assert(sizeof(AabbUniforms) == 64, "AabbUniforms must be 64 bytes");

/** @brief Interleaved wireframe line vertex carrying world position and linear RGBA color (32 bytes). */
struct alignas(16) AabbVertex {
    glm::vec3 pos{0.0f};   ///< World-space endpoint position.
    float _pad{0.0f};      ///< 16-byte alignment padding.
    glm::vec4 color{1.0f}; ///< Linear RGBA vertex color.
};

static_assert(sizeof(AabbVertex) == 32, "AabbVertex must be 32 bytes");

/**
 * @class AabbRenderer
 * @brief Manages batched wireframe line rendering for AABBs and Quadtree cells in a single draw call.
 */
class AabbRenderer {
public:
    AabbRenderer() = default;
    ~AabbRenderer();

    AabbRenderer(const AabbRenderer&) = delete;
    AabbRenderer& operator=(const AabbRenderer&) = delete;
    AabbRenderer(AabbRenderer&& other) noexcept;
    AabbRenderer& operator=(AabbRenderer&& other) noexcept;

    /** @brief Creates wireframe pipeline, uniform ring, and initial dynamic vertex buffer. */
    core::Result<void> Initialize(rhi::Device* device, rhi::Format colorFormat, uint32_t sampleCount,
                                  rhi::Format depthFormat = rhi::Format::Depth32Float);
    /** @brief Hot-reloads `aabb.wgsl` and rebuilds the wireframe pipeline. */
    core::Result<void> ReloadShader();
    /** @brief Releases all owned RHI buffers, layouts, and pipeline handles. */
    void Shutdown() noexcept;

    /** @brief Appends the 12 edges of an axis-aligned bounding box to the current CPU batch. */
    void AppendAABBLines(const core::AABB& aabb, const glm::vec4& color);
    /** @brief Appends a single colored line segment from `a` to `b`. */
    void AppendLineSegment(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color);
    /** @brief Enqueues the root scene AABB and/or per-primitive world AABBs. */
    void BatchSceneAABBs(const scene::Scene& scene, bool showSceneAABB = true, bool showPrimitiveAABBs = true);
    /** @brief Enqueues all populated XZ quadtree cell boundaries. */
    void BatchQuadtreeBounds(const scene::Quadtree& quadtree);
    /** @brief Uploads pending wireframe vertices and records a single `line-list` draw call. */
    void FlushAABBLines(rhi::RenderPassEncoder& pass, const glm::mat4& viewProj);
    /** @brief Convenience helper that batches and immediately flushes a single AABB. */
    void RenderAABB(rhi::RenderPassEncoder& pass, const core::AABB& aabb, const glm::mat4& viewProj,
                    const glm::vec4& color);

    /** @brief Resets per-frame ring write offsets at the start of a new frame. */
    void ResetFrameOffset() noexcept {
        aabbFrameByteOffset_ = 0;
        aabbUniformSlot_ = 0;
    }
    /** @brief Returns `true` when the wireframe pipeline is ready for rendering. */
    [[nodiscard]] bool IsInitialized() const noexcept { return static_cast<bool>(aabbPipeline_); }

private:
    core::Result<void> CreateRenderPipeline(rhi::ShaderHandle shaderModule);

    rhi::Device* device_{nullptr};
    rhi::Format colorFormat_{rhi::Format::RGBA16Float};
    uint32_t sampleCount_{4};
    rhi::Format depthFormat_{rhi::Format::Depth32Float};

    PipelineLayoutHandle aabbPipelineLayout_{};
    RenderPipelineHandle aabbPipeline_{};
    BindGroupLayoutHandle aabbBindGroupLayout_{};
    BufferHandle aabbVertexBuffer_{};
    BufferHandle aabbUniformBuffer_{};
    BindGroupHandle aabbBindGroup_{};
    static constexpr uint32_t kMaxUniformSlots{16};
    static constexpr uint32_t kUniformStride{256};

    size_t aabbVertexBufferSize_{0};
    size_t aabbFrameByteOffset_{0};
    uint32_t aabbUniformSlot_{0};

    std::vector<AabbVertex> batchedAabbVertices_{};
};

} // namespace bgl::gpu

#endif // BGL_GPU_AABBRENDERER_HPP
