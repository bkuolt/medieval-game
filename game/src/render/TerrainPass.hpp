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

/**
 * @brief GPU uniform block consumed by `terrain.wgsl` (16-byte aligned, 176 bytes).
 */
struct alignas(16) TerrainUniforms {
    glm::mat4 viewProj{1.0f};                       ///< Active camera view-projection matrix.
    glm::mat4 lightViewProj{1.0f};                  ///< Directional shadow-map light matrix.
    glm::vec4 sunDirRain{0.35f, 1.0f, 0.25f, 0.0f}; ///< Unit sun direction XYZ and rain wetness W.
    glm::vec4 params{256.0f, 0.25f, 0.0f, 0.0f};    ///< World size, tiling scale, and elapsed time.
    glm::vec4 camPos{0.0f, 20.0f, 20.0f, 1.0f};     ///< World-space camera position.
};
static_assert(sizeof(TerrainUniforms) == 176, "TerrainUniforms must be 176 bytes");

/**
 * @class TerrainPass
 * @brief Owns the 4×4 chunk meshes, splatmap/AO GPU textures, 4 material layers, and terrain pipeline.
 */
class TerrainPass {
public:
    TerrainPass() = default;
    ~TerrainPass();

    TerrainPass(const TerrainPass&) = delete;
    TerrainPass& operator=(const TerrainPass&) = delete;

    /** @brief Compiles `terrain.wgsl`, loads grass/dirt/cobble/rock textures, and uploads chunk buffers. */
    bgl::core::Result<void> Initialize(bgl::rhi::Device* device, bgl::rhi::BindGroupLayoutHandle sceneGlobalsBgl,
                                       uint32_t sampleCount, const sim::TerrainWorld& terrain);

    /** @brief Syncs dirty height/splatmap/AO data and draws frustum-visible terrain chunks. */
    void Render(bgl::rhi::RenderPassEncoder& pass, const bgl::gpu::FrameView& frameView,
                bgl::rhi::BindGroupHandle sceneGlobalsBg, sim::TerrainWorld& terrain, const glm::mat4& lightViewProj,
                const glm::vec3& sunDir, float rainWetness, float timeSec);

    /** @brief Releases all terrain GPU buffers, textures, and pipeline objects. */
    void Shutdown() noexcept;

    /** @brief Returns `true` after @ref Initialize succeeds and before @ref Shutdown. */
    [[nodiscard]] bool IsInitialized() const noexcept { return static_cast<bool>(pipeline_); }

private:
    struct ChunkMesh {
        bgl::rhi::UniqueBuffer vertexBuffer{};
        bgl::core::AABB bounds{};
    };

    struct LayerTexture {
        bgl::rhi::UniqueTexture texture{};
        bgl::rhi::UniqueTextureView view{};
    };

    bgl::core::Result<LayerTexture> LoadPngTexture(const char* relativePath, const char* label);
    void BuildChunkMeshes(const sim::TerrainWorld& terrain, uint16_t dirtyMask);

    bgl::rhi::Device* device_{nullptr};
    bgl::rhi::UniqueShader shader_{};
    bgl::rhi::UniqueBindGroupLayout group1Bgl_{};
    bgl::rhi::UniquePipelineLayout pipelineLayout_{};
    bgl::rhi::UniqueRenderPipeline pipeline_{};
    bgl::rhi::UniqueBuffer uniformBuffer_{};
    bgl::rhi::UniqueSampler sampler_{};
    bgl::rhi::UniqueBindGroup group1Bg_{};

    LayerTexture splatTex_{};
    LayerTexture aoTex_{};
    LayerTexture grassTex_{};
    LayerTexture dirtTex_{};
    LayerTexture cobbleTex_{};
    LayerTexture rockTex_{};

    bgl::rhi::UniqueBuffer sharedIndexBuffer_{};
    uint32_t sharedIndexCount_{0};
    std::vector<ChunkMesh> chunks_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_TERRAINPASS_HPP
