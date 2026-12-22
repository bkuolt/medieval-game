/**
 * @file MinimapPass.hpp
 * @brief Circular rotating 2D arcade minimap rendered in OnRenderOverlay (swapchain pass, sampleCount = 1).
 */
#ifndef RACER_RENDER_MINIMAPPASS_HPP
#define RACER_RENDER_MINIMAPPASS_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <span>

namespace racer::render {

struct MinimapMarker {
    glm::vec2 worldXZ{0.0f};
    glm::vec4 color{1.0f};
    float radiusM{8.5f};
};

struct MinimapVertex {
    glm::vec2 pos{0.0f};
    glm::vec4 color{1.0f};
    float mode{0.0f};
};
static_assert(sizeof(MinimapVertex) == 28, "MinimapVertex must be 28 bytes");

struct alignas(16) MinimapUniforms {
    glm::vec4 centerRadiusPx{1140.0f, 118.0f, 88.0f, 0.0f};
    glm::vec4 carPose{0.0f, 0.0f, 0.0f, 1.0f};
    glm::vec4 mapScale{210.0f, 1280.0f, 720.0f, 0.0f};
    glm::vec4 borderColor{0.96f, 0.98f, 1.0f, 0.95f};
};
static_assert(sizeof(MinimapUniforms) == 64, "MinimapUniforms must be 64 bytes");

class MinimapPass {
public:
    MinimapPass() = default;
    ~MinimapPass();

    MinimapPass(const MinimapPass&) = delete;
    MinimapPass& operator=(const MinimapPass&) = delete;

    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                       const sim::TrackSpline& track, const sim::TrackDef& trackDef);

    bgl::core::Result<void> RebuildGeometry(const sim::TrackSpline& track, const sim::TrackDef& trackDef);

    void Render(bgl::rhi::RenderPassEncoder& swapchainPass, uint32_t viewportWidth, uint32_t viewportHeight,
                const sim::ArcadeCarState& car, std::span<const MinimapMarker> markers = {},
                float speedLineIntensity = 0.0f, float timeSec = 0.0f);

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
    bgl::gpu::BufferHandle dynVb_{};
    bgl::gpu::BufferHandle dynIb_{};
    uint32_t indexCount_{0};
};

} // namespace racer::render

#endif // RACER_RENDER_MINIMAPPASS_HPP
