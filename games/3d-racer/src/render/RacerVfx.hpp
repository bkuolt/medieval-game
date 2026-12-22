/**
 * @file RacerVfx.hpp
 * @brief Pre-allocated drift tire smoke, velocity-stretched HDR sparks, and exhaust backfire/nitro VFX.
 */
#ifndef RACER_RENDER_RACERVFX_HPP
#define RACER_RENDER_RACERVFX_HPP

#include "core/Sprite.hpp"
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
    static constexpr size_t kMaxParticles{256};

    void Initialize();
    void Clear() noexcept;

    void UpdateAndSubmit(bgl::gpu::SpriteRenderer& spriteRenderer, const sim::ArcadeCarState& car,
                         const CarVisualRig& rig, std::span<const sim::SimEvent> events, const glm::mat4& viewMatrix,
                         float dt);

private:
    enum class Kind : uint8_t { Smoke = 0, Spark, Flame };

    struct Particle {
        Kind kind{Kind::Smoke};
        glm::vec3 pos{0.0f};
        glm::vec3 vel{0.0f};
        glm::vec4 color{1.0f};
        float age{0.0f};
        float life{0.5f};
        float sizeStart{0.4f};
        float sizeEnd{1.8f};
        float floorY{0.0f};
        bool alive{false};
    };

    void Spawn(const Particle& p) noexcept;
    [[nodiscard]] float NextRand01() noexcept;

    std::shared_ptr<bgl::core::SpriteTexture> smokeTex_{};
    std::shared_ptr<bgl::core::SpriteTexture> sparkTex_{};
    std::shared_ptr<bgl::core::SpriteTexture> flameTex_{};

    std::vector<Particle> pool_{};
    size_t cursor_{0};
    float smokeAccum_{0.0f};
    float sparkAccum_{0.0f};
    float flameAccum_{0.0f};
    float backfireTimer_{0.0f};
    uint32_t rngState_{0x51A9C0DEu};
};

} // namespace racer::render

#endif // RACER_RENDER_RACERVFX_HPP
