/**
 * @file TerrainPass.hpp
 * @brief Renders the 256x256 settlement terrain in 4x4 frustum-culled chunks using terrain.wgsl.
 */
#ifndef MEDIEVAL_RENDER_TERRAINPASS_HPP
#define MEDIEVAL_RENDER_TERRAINPASS_HPP

#include "core/Types.hpp"
#include "gpu/Pipeline.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include "sim/TerrainWorld.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace medieval::render {

struct alignas(16) TerrainUniforms {
    glm::mat4 viewProj{1.0f};
    glm::mat4 lightViewProj{1.0f};
    glm::vec4 sunDirRain{0.35f, 1.0f, 0.25f, 0.0f};
    glm::vec4 params{256.0f, 0.25f, 0.0f, 0.0f};
};
static_assert(sizeof(TerrainUniforms) == 160, "TerrainUniforms must be 160 bytes");

/**
 * @class TerrainPass
 * @brief Owns the 4x4 chunk meshes, splatmap GPU texture, 4 terrain albedo textures, and terrain pipeline.
 */
class TerrainPass {
public:
    TerrainPass() = default;
    ~TerrainPass();

    TerrainPass(const TerrainPass&) = delete;
    TerrainPass& operator=(const TerrainPass&) = delete;

    bgl::core::Result<void> Initialize(bgl::rhi::Device* device,
                                       bgl::rhi::BindGroupLayoutHandle sceneGlobalsBgl,
                                       uint32_t sampleCount,
                                       const sim::TerrainWorld& terrain);

    void Render(bgl::rhi::RenderPassEncoder& pass,
                const bgl::gpu::FrameView& frameView,
                bgl::rhi::BindGroupHandle sceneGlobalsBg,
                sim::TerrainWorld& terrain,
                const glm::mat4& lightViewProj,
                const glm::vec3& sunDir,
                float rainWetness,
                float timeSec);

    void Shutdown() noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return static_cast<bool>(pipeline_); }

private:
    struct ChunkMesh {
        bgl::rhi::UniqueBuffer vertexBuffer{};
        bgl::rhi::UniqueBuffer indexBuffer{};
        uint32_t indexCount{0};
        bgl::core::AABB bounds{};
    };

    struct LayerTexture {
        bgl::rhi::UniqueTexture texture{};
        bgl::rhi::UniqueTextureView view{};
    };

    bgl::core::Result<LayerTexture> LoadPngTexture(const char* relativePath, const char* label);
    void BuildChunkMeshes(const sim::TerrainWorld& terrain);

    bgl::rhi::Device* device_{nullptr};
    bgl::rhi::UniqueShader shader_{};
    bgl::rhi::UniqueBindGroupLayout group1Bgl_{};
    bgl::rhi::UniquePipelineLayout pipelineLayout_{};
    bgl::rhi::UniqueRenderPipeline pipeline_{};
    bgl::rhi::UniqueBuffer uniformBuffer_{};
    bgl::rhi::UniqueSampler sampler_{};
    bgl::rhi::UniqueBindGroup group1Bg_{};

    LayerTexture splatTex_{};
    LayerTexture grassTex_{};
    LayerTexture dirtTex_{};
    LayerTexture cobbleTex_{};
    LayerTexture rockTex_{};

    std::vector<ChunkMesh> chunks_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_TERRAINPASS_HPP
