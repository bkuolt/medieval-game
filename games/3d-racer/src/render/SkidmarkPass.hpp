/**
 * @file SkidmarkPass.hpp
 * @brief Zero-allocation ring-buffered tire skidmarks rendered inside OnRenderTransparent.
 */
#ifndef RACER_RENDER_SKIDMARKPASS_HPP
#define RACER_RENDER_SKIDMARKPASS_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "gpu/Pipeline.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>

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

    SkidmarkPass() = default;
    ~SkidmarkPass();

    SkidmarkPass(const SkidmarkPass&) = delete;
    SkidmarkPass& operator=(const SkidmarkPass&) = delete;

    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, uint32_t sampleCount);

    void EmitWheelTrail(int wheelIdx, const glm::vec3& contactPos, const glm::vec3& rightDir, float alpha, bool active);
    void Clear() noexcept;

    void Render(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView);

    void Shutdown() noexcept;

private:
    bgl::rhi::Device* device_{nullptr};
    bgl::gpu::ShaderModuleHandle shader_{};
    bgl::gpu::BindGroupLayoutHandle bgl_{};
    bgl::gpu::PipelineLayoutHandle pipelineLayout_{};
    bgl::gpu::RenderPipelineHandle pipeline_{};
    bgl::gpu::BufferHandle uniformBuffer_{};
    bgl::gpu::BindGroupHandle bindGroup_{};
    bgl::gpu::BufferHandle vb_{};
    bgl::gpu::BufferHandle ib_{};

    uint32_t writeCursor_{0};
    uint32_t activeQuads_{0};
    std::vector<SkidVertex> pendingVerts_{};
    std::vector<uint32_t> pendingOffsets_{};
    std::array<bool, kMaxTrails> prevValid_{};
    std::array<glm::vec3, kMaxTrails> prevPos_{};
    std::array<glm::vec3, kMaxTrails> prevRight_{};
};

} // namespace racer::render

#endif // RACER_RENDER_SKIDMARKPASS_HPP
