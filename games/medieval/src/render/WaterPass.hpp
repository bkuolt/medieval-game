/**
 * @file WaterPass.hpp
 * @brief Renders the animated creek surface at Y = -0.8 m using water.wgsl.
 */
#ifndef MEDIEVAL_RENDER_WATERPASS_HPP
#define MEDIEVAL_RENDER_WATERPASS_HPP

#include "core/Types.hpp"
#include "gpu/Pipeline.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include "sim/TerrainWorld.hpp"
#include <cstdint>
#include <glm/glm.hpp>

namespace medieval::render {

/**
 * @brief GPU uniform block consumed by `water.wgsl` (16-byte aligned, 112 bytes).
 */
struct alignas(16) WaterUniforms {
    glm::mat4 viewProj{1.0f};                                                ///< Active camera view-projection matrix.
    glm::vec4 waterParams{0.0f, sim::TerrainWorld::kWaterLevel, 0.0f, 0.0f}; ///< Time, water level, rain, unused.
    glm::vec4 sunDir{0.35f, 1.0f, 0.25f, 0.0f};                              ///< Unit sun direction XYZ.
    glm::vec4 cameraPos{0.0f, 15.0f, 20.0f, 0.0f};                           ///< World-space camera position XYZ.
};
static_assert(sizeof(WaterUniforms) == 112, "WaterUniforms must be 112 bytes");

/**
 * @class WaterPass
 * @brief Generates river, millpond, and tributary meshes (storing `bedDepth` in vertex `tangent.x`)
 *        and renders Fresnel/cubemap/Beer-Lambert water inside `OnRenderTransparent`.
 */
class WaterPass {
public:
    WaterPass() = default;
    ~WaterPass();

    WaterPass(const WaterPass&) = delete;
    WaterPass& operator=(const WaterPass&) = delete;

    /** @brief Compiles `water.wgsl` and builds water strip geometry from `terrain`. */
    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, uint32_t sampleCount,
                                       const sim::TerrainWorld& terrain);
    /** @brief Binds the environment cubemap used for Fresnel sky and horizon reflections. */
    void SetEnvironmentCubemap(bgl::rhi::TextureViewHandle envView, bgl::rhi::SamplerHandle sampler);

    /** @brief Draws the water surface with animated dual-normal ripples and Beer-Lambert absorption. */
    void Render(bgl::rhi::RenderPassEncoder& pass, const bgl::gpu::FrameView& frameView, const glm::vec3& sunDir,
                float rainIntensity, float timeSec);

    /** @brief Releases all RHI buffers, pipeline objects, and bind groups. */
    void Shutdown() noexcept;

private:
    bgl::rhi::Device* device_{nullptr};
    bgl::rhi::UniqueShader shader_{};
    bgl::rhi::UniqueBindGroupLayout bgl_{};
    bgl::rhi::UniquePipelineLayout pipelineLayout_{};
    bgl::rhi::UniqueRenderPipeline pipeline_{};
    bgl::rhi::UniqueBuffer uniformBuffer_{};
    bgl::rhi::UniqueBindGroup bindGroup_{};
    bgl::rhi::TextureViewHandle envView_{};
    bgl::rhi::SamplerHandle envSampler_{};
    bgl::rhi::UniqueBuffer vertexBuffer_{};
    bgl::rhi::UniqueBuffer indexBuffer_{};
    uint32_t indexCount_{0};
    bgl::core::AABB bounds_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_WATERPASS_HPP
