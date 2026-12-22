/**
 * @file RacerVfx.hpp
 * @brief Next-Gen GPU particle VFX (16k Additive streaks + 6k Alpha-Blend clouds) + soft light halos.
 */
#ifndef RACER_RENDER_RACERVFX_HPP
#define RACER_RENDER_RACERVFX_HPP

#include "core/Sprite.hpp"
#include "gpu/GpuParticleSystem.hpp"
#include "gpu/SpriteRenderer.hpp"
#include "render/RacerPrefabManager.hpp"
#include "sim/RacerTypes.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <span>
#include <vector>

namespace racer::render {

class RacerVfx {
public:
    void Initialize();
    void Clear() noexcept;

    void UpdateAndEmit(bgl::gpu::GpuParticleSystem& additiveGpu, bgl::gpu::GpuParticleSystem& smokeGpu,
                       bgl::gpu::SpriteRenderer& spriteRenderer, const sim::ArcadeCarState& car,
                       const CarVisualRig& rig, std::span<const sim::SimEvent> events, bool isRain, bool isNight,
                       std::string_view biome, std::span<const glm::vec3> waterfallPositions, float dt);

private:
    [[nodiscard]] float NextRand01() noexcept;

    std::shared_ptr<bgl::core::SpriteTexture> haloTex_{};
    std::vector<bgl::gpu::GpuParticle> addBatch_{};
    std::vector<bgl::gpu::GpuParticle> smokeBatch_{};

    float smokeAccum_{0.0f};
    float sparkAccum_{0.0f};
    float flameAccum_{0.0f};
    float sprayAccum_{0.0f};
    float slipAccum_{0.0f};
    float ambientAccum_{0.0f};
    float backfireTimer_{0.0f};
    uint32_t rngState_{0x51A9C0DEu};
};

} // namespace racer::render

#endif // RACER_RENDER_RACERVFX_HPP
