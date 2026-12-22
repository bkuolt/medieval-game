/**
 * @file GpuParticleSystem.hpp
 * @brief GPU compute ring-buffer particle simulator and HDR instanced billboard renderer.
 */
#ifndef BGL_GPU_GPUPARTICLESYSTEM_HPP
#define BGL_GPU_GPUPARTICLESYSTEM_HPP

#include "core/Types.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include "rhi/Types.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <span>

namespace bgl::gpu {

struct alignas(16) GpuParticle {
    glm::vec4 posSize{0.0f, 0.0f, 0.0f, 0.25f};
    glm::vec4 velLife{0.0f, 0.0f, 0.0f, 0.0f};
    glm::vec4 color{1.0f};
    glm::vec4 params{1.0f, 1.0f, 0.2f, 0.0f}; // maxLife, gravityScale, drag, floorY
};
static_assert(sizeof(GpuParticle) == 64, "GpuParticle must be 64 bytes");

/**
 * @class GpuParticleSystem
 * @brief Ring-buffer GPU particle simulation and rendering pass.
 */
class GpuParticleSystem {
public:
    static constexpr uint32_t kDefaultMaxParticles{16384u};

    GpuParticleSystem() = default;
    ~GpuParticleSystem() { Shutdown(); }

    GpuParticleSystem(const GpuParticleSystem&) = delete;
    GpuParticleSystem& operator=(const GpuParticleSystem&) = delete;

    core::Result<void> Initialize(rhi::Device* device, rhi::Format hdrFormat, uint32_t sampleCount = 4,
                                  uint32_t maxParticles = kDefaultMaxParticles, bool additiveBlend = true,
                                  bool weatherBox = false);
    void Shutdown() noexcept;

    void Emit(std::span<const GpuParticle> spawns);
    void Simulate(rhi::CommandEncoder& encoder, float dt);
    void SimulateWeather(rhi::CommandEncoder& encoder, const glm::vec3& camPos, float dt, uint32_t mode,
                         float intensity, const glm::vec3& windVel);
    void SetLinearDepthView(rhi::TextureViewHandle linearDepthView) noexcept;
    void Render(rhi::RenderPassEncoder& pass, const glm::mat4& viewProj, const glm::vec3& camRight,
                const glm::vec3& camUp);

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }
    [[nodiscard]] uint32_t GetMaxParticles() const noexcept { return maxParticles_; }

private:
    struct alignas(16) SimUniforms {
        glm::vec4 simParams{0.0f};
    };
    struct alignas(16) WeatherSimUniforms {
        glm::vec4 camPosDt{0.0f};
        glm::vec4 boxParams{20.0f, 11.0f, 20.0f, 1.0f};
        glm::vec4 windTime{0.0f};
        glm::vec4 counts{0.0f};
    };
    static_assert(sizeof(WeatherSimUniforms) == 64, "WeatherSimUniforms must be 64 bytes");
    struct alignas(16) RenderUniforms {
        glm::mat4 viewProj{1.0f};
        glm::vec4 camRight{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec4 camUp{0.0f, 1.0f, 0.0f, 0.0f};
        glm::vec4 renderParams{1.0f, 0.65f, 0.0f, 0.0f}; // x = isAdditive, y = softFadeDistM
    };

    void RebuildRenderBindGroup(rhi::TextureViewHandle depthView) noexcept;

    rhi::Device* device_{nullptr};
    uint32_t maxParticles_{kDefaultMaxParticles};
    uint32_t writeCursor_{0};
    float elapsedSec_{0.0f};
    bool additiveBlend_{true};
    bool weatherBox_{false};
    bool initialized_{false};

    rhi::UniqueBuffer particleBuffer_{};
    rhi::UniqueBuffer simUniformBuffer_{};
    rhi::UniqueBuffer renderUniformBuffer_{};
    rhi::UniqueTexture fallbackDepthTex_{};
    rhi::UniqueTextureView fallbackDepthView_{};
    rhi::TextureViewHandle boundDepthView_{};

    rhi::UniqueBindGroupLayout simBgl_{};
    rhi::UniqueBindGroup simBg_{};
    rhi::UniqueComputePipeline simPipeline_{};

    rhi::UniqueBindGroupLayout renderBgl_{};
    rhi::UniqueBindGroup renderBg_{};
    rhi::UniqueRenderPipeline renderPipeline_{};
};

} // namespace bgl::gpu

#endif // BGL_GPU_GPUPARTICLESYSTEM_HPP
