/**
 * @file SkidmarkPass.hpp
 * @brief Tire skidmarks via `bgl::gpu::RibbonTrailPass` plus soft oval contact AO decals.
 */
#ifndef RACER_RENDER_SKIDMARKPASS_HPP
#define RACER_RENDER_SKIDMARKPASS_HPP

#include "core/Types.hpp"
#include "gpu/Pipeline.hpp"
#include "gpu/PipelineBuilder.hpp"
#include "gpu/RibbonTrailPass.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <span>

namespace racer::render {

struct SkidVertex {
    glm::vec3 position{0.0f};
    glm::vec2 uv{0.0f};
    float alpha{0.0f};
};
static_assert(sizeof(SkidVertex) == 24, "SkidVertex must be 24 bytes");

struct alignas(16) SkidUniforms {
    glm::mat4 viewProj{1.0f};
};
static_assert(sizeof(SkidUniforms) == 64, "SkidUniforms must be 64 bytes");

class SkidmarkPass {
public:
    static constexpr uint32_t kMaxQuads{8192};
    static constexpr size_t kMaxTrails{16};

    struct ContactShadowDesc {
        glm::vec3 worldPos{0.0f};
        float yawRad{0.0f};
        float groundY{0.0f};
        float heightAboveGroundM{0.0f};
    };

    SkidmarkPass() = default;
    ~SkidmarkPass();

    SkidmarkPass(const SkidmarkPass&) = delete;
    SkidmarkPass& operator=(const SkidmarkPass&) = delete;

    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, uint32_t sampleCount);

    void EmitWheelTrail(int wheelIdx, const glm::vec3& contactPos, const glm::vec3& rightDir, float alpha, bool active);
    void Clear() noexcept;

    void Render(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView,
                std::span<const ContactShadowDesc> contactShadows = {});

    void Shutdown() noexcept;

private:
    bgl::rhi::Device* device_{nullptr};
    bgl::gpu::RibbonTrailPass trails_{};

    bgl::rhi::UniqueShader contactShader_{};
    bgl::rhi::UniquePipelineLayout contactPipelineLayout_{};
    bgl::rhi::UniqueRenderPipeline contactPipeline_{};
    bgl::gpu::UniformBindGroup<SkidUniforms> contactUbo_{};
    bgl::rhi::UniqueBuffer contactVb_{};
    bgl::rhi::UniqueBuffer contactIb_{};
};

} // namespace racer::render

#endif // RACER_RENDER_SKIDMARKPASS_HPP
