/**
 * @file BeachTerrainPass.hpp
 * @brief Procedural coastal beach, cliff, and headland terrain pass for Coral Coast Loop.
 */
#ifndef RACER_RENDER_BEACHTERRAINPASS_HPP
#define RACER_RENDER_BEACHTERRAINPASS_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "gpu/Pipeline.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "sim/TrackSpline.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <string_view>
#include <vector>

namespace racer::render {

struct TerrainVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec4 zones{1.0f, 0.0f, 0.0f, 0.0f}; ///< x=sand, y=cliff, z=grass, w=shoreSignedY
};
static_assert(sizeof(TerrainVertex) == 40, "TerrainVertex must be 40 bytes");

struct alignas(16) TerrainUniforms {
    glm::mat4 viewProj{1.0f};
    glm::mat4 lightViewProj{1.0f};
    glm::vec4 params{0.0f}; ///< x=timeSec, y=oceanLevelY
};
static_assert(sizeof(TerrainUniforms) == 144, "TerrainUniforms must be 144 bytes");

class BeachTerrainPass {
public:
    BeachTerrainPass() = default;
    ~BeachTerrainPass();

    BeachTerrainPass(const BeachTerrainPass&) = delete;
    BeachTerrainPass& operator=(const BeachTerrainPass&) = delete;

    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, bgl::rhi::BindGroupLayoutHandle sceneGlobalsBgl,
                                       uint32_t sampleCount, const sim::TrackSpline& track, float oceanLevelY = 0.0f,
                                       std::string_view biome = "beach");

    bgl::core::Result<void> RebuildGeometry(const sim::TrackSpline& track, float oceanLevelY = 0.0f,
                                            std::string_view biome = "beach");

    void Render(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView,
                bgl::rhi::BindGroupHandle sceneGlobalsBg, const glm::mat4& lightViewProj, float timeSec);

    void Shutdown() noexcept;

private:
    bgl::rhi::Device* device_{nullptr};
    bgl::gpu::ShaderModuleHandle shader_{};
    bgl::gpu::BindGroupLayoutHandle group1Bgl_{};
    bgl::gpu::PipelineLayoutHandle pipelineLayout_{};
    bgl::gpu::RenderPipelineHandle pipeline_{};
    bgl::gpu::BufferHandle uniformBuffer_{};
    bgl::gpu::SamplerHandle envSampler_{};
    bgl::gpu::BindGroupHandle group1Bg_{};
    bgl::gpu::BufferHandle vb_{};
    bgl::gpu::BufferHandle ib_{};
    struct TerrainChunk {
        bgl::core::AABB bounds{};
        uint32_t lod0FirstIndex{0};
        uint32_t lod0IndexCount{0};
        uint32_t lod1FirstIndex{0};
        uint32_t lod1IndexCount{0};
        bool wasLod0{false};
    };

    static constexpr int kChunkCountPerSide{8};
    std::vector<TerrainChunk> chunks_{};
    uint32_t indexCount_{0};
    float lod0DistM_{320.0f};
    float oceanLevelY_{0.0f};
    float biomeId_{0.0f};
};

} // namespace racer::render

#endif // RACER_RENDER_BEACHTERRAINPASS_HPP
