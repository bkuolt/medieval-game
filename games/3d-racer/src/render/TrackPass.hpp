/**
 * @file TrackPass.hpp
 * @brief Procedural track HDR render pass + barrier/bridge directional shadow pass.
 */
#ifndef RACER_RENDER_TRACKPASS_HPP
#define RACER_RENDER_TRACKPASS_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "gpu/Pipeline.hpp"
#include "render/TrackMeshBuilder.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace racer::render {

struct alignas(16) TrackUniforms {
    glm::mat4 viewProj{1.0f};
    glm::mat4 lightViewProj{1.0f};
    glm::vec4 params{0.0f, 14.0f, 0.0f, 0.0f}; ///< x = timeSec, y = trackWidthM, z = isNight
};
static_assert(sizeof(TrackUniforms) == 144, "TrackUniforms must be 144 bytes");

struct alignas(16) TrackShadowUniforms {
    glm::mat4 lightViewProj{1.0f};
};
static_assert(sizeof(TrackShadowUniforms) == 64, "TrackShadowUniforms must be 64 bytes");

class TrackPass {
public:
    TrackPass() = default;
    ~TrackPass();

    TrackPass(const TrackPass&) = delete;
    TrackPass& operator=(const TrackPass&) = delete;

    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, bgl::rhi::BindGroupLayoutHandle sceneGlobalsBgl,
                                       uint32_t sampleCount, const sim::TrackSpline& track,
                                       const std::vector<sim::BoostPadDef>& boostPads);

    bgl::core::Result<void> RebuildGeometry(const sim::TrackSpline& track,
                                            const std::vector<sim::BoostPadDef>& boostPads);

    void RenderShadow(bgl::rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj);

    void Render(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView,
                bgl::rhi::BindGroupHandle sceneGlobalsBg, const glm::mat4& lightViewProj, float timeSec,
                bool isNight = false);

    void Shutdown() noexcept;

private:
    struct ChunkRange {
        bgl::core::AABB bounds{};
        uint32_t firstIndex{0};
        uint32_t indexCount{0};
        uint32_t shadowFirstIndex{0};
        uint32_t shadowIndexCount{0};
    };

    bgl::rhi::Device* device_{nullptr};
    bgl::gpu::ShaderModuleHandle shader_{};
    bgl::gpu::ShaderModuleHandle shadowShader_{};
    bgl::gpu::BindGroupLayoutHandle group1Bgl_{};
    bgl::gpu::PipelineLayoutHandle pipelineLayout_{};
    bgl::gpu::RenderPipelineHandle pipeline_{};
    bgl::gpu::BufferHandle uniformBuffer_{};
    bgl::gpu::SamplerHandle envSampler_{};
    bgl::gpu::BindGroupHandle group1Bg_{};

    bgl::gpu::BindGroupLayoutHandle shadowBgl_{};
    bgl::gpu::PipelineLayoutHandle shadowPipelineLayout_{};
    bgl::gpu::RenderPipelineHandle shadowPipeline_{};
    bgl::gpu::BufferHandle shadowUniformBuffer_{};
    std::array<bgl::gpu::BindGroupHandle, 4> shadowBgSlots_{};
    uint32_t shadowUboSlot_{0};

    bgl::gpu::BufferHandle mergedVb_{};
    bgl::gpu::BufferHandle mergedIb_{};
    bgl::gpu::BufferHandle mergedShadowIb_{};
    std::vector<ChunkRange> chunks_{};
    float nominalWidthM_{14.0f};
};

} // namespace racer::render

#endif // RACER_RENDER_TRACKPASS_HPP
