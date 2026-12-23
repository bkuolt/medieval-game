/**
 * @file OceanPass.hpp
 * @brief Transparent stylized coastal ocean pass with turquoise shallows and animated surf waves.
 */
#ifndef RACER_RENDER_OCEANPASS_HPP
#define RACER_RENDER_OCEANPASS_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "gpu/Pipeline.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "sim/TrackSpline.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <string_view>
#include <vector>

namespace racer::render {

struct OceanVertex {
    glm::vec3 position{0.0f};
    float shoreDepth{0.0f};
};
static_assert(sizeof(OceanVertex) == 16, "OceanVertex must be 16 bytes");

struct alignas(16) OceanUniforms {
    glm::mat4 viewProj{1.0f};
    glm::vec4 oceanParams{0.0f};
    glm::vec4 sunDir{0.35f, 1.0f, 0.25f, 0.7f};
    glm::vec4 cameraPos{0.0f};
    glm::vec4 horizonFogColor{0.72f, 0.87f, 0.95f, 140.0f};
    glm::vec4 horizonFogParams{0.0011f, 0.88f, 0.0f, 0.0f};
};
static_assert(sizeof(OceanUniforms) == 144, "OceanUniforms must be 144 bytes");

class OceanPass {
public:
    OceanPass() = default;
    ~OceanPass();

    OceanPass(const OceanPass&) = delete;
    OceanPass& operator=(const OceanPass&) = delete;

    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, uint32_t sampleCount, const sim::TrackSpline& track,
                                       float oceanLevelY = 0.0f, std::string_view biome = "beach");

    void SetEnvironmentCubemap(bgl::rhi::TextureViewHandle envView, bgl::rhi::SamplerHandle sampler);

    bgl::core::Result<void> RebuildGeometry(const sim::TrackSpline& track, float oceanLevelY = 0.0f,
                                            std::string_view biome = "beach");

    void Render(bgl::rhi::RenderPassEncoder& transparentPass, const bgl::gpu::FrameView& frameView,
                const glm::vec3& sunDir, float solarElev, const bgl::gpu::PipelineManager::HorizonFogConfig& fog,
                float timeSec, float rainIntensity = 0.0f);

    void Shutdown() noexcept;

private:
    bgl::rhi::Device* device_{nullptr};
    bgl::gpu::ShaderModuleHandle shader_{};
    bgl::gpu::BindGroupLayoutHandle bgl_{};
    bgl::gpu::PipelineLayoutHandle pipelineLayout_{};
    bgl::gpu::RenderPipelineHandle pipeline_{};
    bgl::gpu::BufferHandle uniformBuffer_{};
    bgl::gpu::BindGroupHandle bindGroup_{};
    bgl::rhi::TextureViewHandle envView_{};
    bgl::rhi::SamplerHandle envSampler_{};
    struct OceanChunk {
        bgl::core::AABB bounds{};
        uint32_t firstIndex{0};
        uint32_t indexCount{0};
    };

    bgl::gpu::BufferHandle vb_{};
    bgl::gpu::BufferHandle ib_{};
    std::vector<OceanChunk> chunks_{};
    uint32_t indexCount_{0};
    float oceanLevelY_{0.0f};
};

} // namespace racer::render

#endif // RACER_RENDER_OCEANPASS_HPP
