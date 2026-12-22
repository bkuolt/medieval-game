/**
 * @file RacerVfx.cpp
 * @brief Procedural smoke, velocity-aligned HDR sparks, and exhaust flames via SpriteRenderer::SubmitBillboard.
 */
#include "render/RacerVfx.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace racer::render {

namespace {

std::shared_ptr<bgl::core::SpriteTexture> CreateSparkStreakTexture() {
    constexpr uint32_t kW{64};
    constexpr uint32_t kH{16};
    std::vector<uint8_t> rgba(static_cast<size_t>(kW) * kH * 4u, 0u);
    for (uint32_t y{0}; y < kH; ++y) {
        const float dy{(static_cast<float>(y) + 0.5f) / static_cast<float>(kH) * 2.0f - 1.0f};
        for (uint32_t x{0}; x < kW; ++x) {
            const float dx{(static_cast<float>(x) + 0.5f) / static_cast<float>(kW) * 2.0f - 1.0f};
            const float r2{dx * dx + dy * dy};
            const float core{std::exp(-r2 * 4.5f)};
            const float halo{std::exp(-r2 * 1.8f) * 0.55f};
            const float a{std::clamp(core + halo, 0.0f, 1.0f)};
            const size_t idx{(static_cast<size_t>(y) * kW + x) * 4u};
            rgba[idx + 0] = 255u;
            rgba[idx + 1] = static_cast<uint8_t>(std::clamp((0.68f + 0.32f * core) * 255.0f, 0.0f, 255.0f));
            rgba[idx + 2] = static_cast<uint8_t>(std::clamp((0.22f + 0.78f * core) * 255.0f, 0.0f, 255.0f));
            rgba[idx + 3] = static_cast<uint8_t>(a * 255.0f);
        }
    }
    return bgl::core::SpriteTexture::FromRGBA8(rgba, kW, kH, false, false);
}

glm::vec3 NodeWorldPos(const std::shared_ptr<bgl::scene::SceneNode>& node, const glm::vec3& fallback) noexcept {
    if (!node) {
        return fallback;
    }
    return glm::vec3{node->worldTransform[3]};
}

} // namespace

void RacerVfx::Initialize() {
    smokeTex_ = bgl::core::SpriteTexture::CreateRadialGlow(64, {0.95f, 0.96f, 0.98f, 0.85f}, false);
    sparkTex_ = CreateSparkStreakTexture();
    flameTex_ = bgl::core::SpriteTexture::CreateRadialGlow(64, {1.0f, 0.90f, 0.65f, 1.0f}, false);
    pool_.assign(kMaxParticles, Particle{});
    cursor_ = 0;
}

void RacerVfx::Clear() noexcept {
    for (auto& p : pool_) {
        p.alive = false;
    }
    cursor_ = 0;
    smokeAccum_ = 0.0f;
    sparkAccum_ = 0.0f;
    flameAccum_ = 0.0f;
    backfireTimer_ = 0.0f;
}

float RacerVfx::NextRand01() noexcept {
    rngState_ += 0x9E3779B9u;
    uint32_t z{rngState_};
    z = (z ^ (z >> 16u)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13u)) * 0xC2B2AE35u;
    z = z ^ (z >> 16u);
    return static_cast<float>(z & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

void RacerVfx::Spawn(const Particle& p) noexcept {
    if (pool_.empty()) {
        return;
    }
    pool_[cursor_] = p;
    pool_[cursor_].alive = true;
    cursor_ = (cursor_ + 1u) % pool_.size();
}

void RacerVfx::UpdateAndSubmit(bgl::gpu::SpriteRenderer& spriteRenderer, const sim::ArcadeCarState& car,
                               const CarVisualRig& rig, std::span<const sim::SimEvent> events,
                               const glm::mat4& viewMatrix, float dt) {
    if (pool_.empty() || dt <= 0.0f) {
        return;
    }
    const float safeDt{std::min(dt, 0.05f)};

    const glm::vec3 carFwd{std::sin(car.yawRad), 0.0f, -std::cos(car.yawRad)};
    const glm::vec3 carRight{std::cos(car.yawRad), 0.0f, std::sin(car.yawRad)};
    const glm::vec3 smokeRL{NodeWorldPos(rig.smokeRL, car.worldPos - carFwd * 1.4f - carRight * 0.83f)};
    const glm::vec3 smokeRR{NodeWorldPos(rig.smokeRR, car.worldPos - carFwd * 1.4f + carRight * 0.83f)};
    const glm::vec3 exhL{NodeWorldPos(rig.exhaustL, car.worldPos - carFwd * 2.18f - carRight * 0.46f)};
    const glm::vec3 exhR{NodeWorldPos(rig.exhaustR, car.worldPos - carFwd * 2.18f + carRight * 0.46f)};

    for (const auto& ev : events) {
        if (ev.type == sim::SimEventType::GearShift || ev.type == sim::SimEventType::StartBoost ||
            ev.type == sim::SimEventType::ExitBoost) {
            backfireTimer_ = std::max(backfireTimer_, 0.22f);
        } else if (ev.type == sim::SimEventType::WallHardImpact || ev.type == sim::SimEventType::WallSoftScrape) {
            const int burst{(ev.type == sim::SimEventType::WallHardImpact) ? 14 : 3};
            for (int i{0}; i < burst; ++i) {
                const glm::vec3 origin{(car.d >= 0.0f) ? smokeRR : smokeRL};
                const glm::vec3 randVel{(-carFwd * (8.0f + 10.0f * NextRand01())) +
                                        carRight * ((NextRand01() - 0.5f) * 6.0f) +
                                        glm::vec3{0.0f, 1.5f + 4.0f * NextRand01(), 0.0f}};
                Spawn(Particle{
                    .kind = Kind::Spark,
                    .pos = origin + glm::vec3{0.0f, 0.25f, 0.0f},
                    .vel = randVel,
                    .color = {3.5f, 1.6f, 0.35f, 1.0f},
                    .life = 0.22f + 0.16f * NextRand01(),
                    .sizeStart = 0.46f,
                    .sizeEnd = 0.20f,
                    .floorY = car.trackGroundY,
                });
            }
        }
    }

    const bool drifting{(car.driftState == sim::DriftState::ActiveDrift || std::abs(car.slipAngleDeg) > 13.0f) &&
                        car.speedKmh > 55.0f};
    if (drifting) {
        const float driftIntensity{std::clamp(std::abs(car.slipAngleDeg) / 36.0f, 0.35f, 1.0f)};
        smokeAccum_ += safeDt * (46.0f * driftIntensity);
        while (smokeAccum_ >= 1.0f) {
            smokeAccum_ -= 1.0f;
            for (const glm::vec3& origin : {smokeRL, smokeRR}) {
                const glm::vec3 jitter{(NextRand01() - 0.5f) * 0.25f, 0.05f, (NextRand01() - 0.5f) * 0.25f};
                Spawn(Particle{
                    .kind = Kind::Smoke,
                    .pos = origin + jitter,
                    .vel = -carFwd * (2.5f + 3.0f * NextRand01()) + glm::vec3{0.0f, 0.95f + 0.8f * NextRand01(), 0.0f},
                    .color = {0.92f, 0.94f, 0.97f, 0.62f * driftIntensity},
                    .life = 0.52f + 0.28f * NextRand01(),
                    .sizeStart = 0.48f,
                    .sizeEnd = 1.95f,
                    .floorY = car.trackGroundY,
                });
            }
        }

        // Stretched orange drift sparks shooting off rear tires / exhaust
        sparkAccum_ += safeDt * (32.0f * driftIntensity);
        while (sparkAccum_ >= 1.0f) {
            sparkAccum_ -= 1.0f;
            const glm::vec3& origin{(NextRand01() < 0.5f) ? smokeRL : smokeRR};
            Spawn(Particle{
                .kind = Kind::Spark,
                .pos = origin + glm::vec3{0.0f, 0.14f, 0.0f},
                .vel = -carFwd * (9.0f + 9.0f * NextRand01()) + carRight * ((NextRand01() - 0.5f) * 5.0f) +
                       glm::vec3{0.0f, 1.2f + 2.8f * NextRand01(), 0.0f},
                .color = {3.4f, 1.5f, 0.35f, 1.0f},
                .life = 0.18f + 0.14f * NextRand01(),
                .sizeStart = 0.42f,
                .sizeEnd = 0.18f,
                .floorY = car.trackGroundY,
            });
        }
    }

    // Exhaust backfire / cyan nitro flames
    const bool nitroOn{car.boostActive || car.boostPadTimer > 0.0f};
    if (backfireTimer_ > 0.0f) {
        backfireTimer_ = std::max(0.0f, backfireTimer_ - safeDt);
    }
    if (nitroOn || backfireTimer_ > 0.0f) {
        flameAccum_ += safeDt * (nitroOn ? 65.0f : 40.0f);
        while (flameAccum_ >= 1.0f) {
            flameAccum_ -= 1.0f;
            const glm::vec4 flameCol{nitroOn ? glm::vec4{0.65f, 2.5f, 3.8f, 0.95f}
                                             : glm::vec4{3.6f, 1.25f, 0.25f, 0.95f}};
            for (const glm::vec3& origin : {exhL, exhR}) {
                Spawn(Particle{
                    .kind = Kind::Flame,
                    .pos = origin - carFwd * 0.08f,
                    .vel = -carFwd * (nitroOn ? 11.0f : 6.5f) + glm::vec3{0.0f, 0.15f, 0.0f},
                    .color = flameCol,
                    .life = nitroOn ? 0.11f : 0.09f,
                    .sizeStart = nitroOn ? 0.34f : 0.26f,
                    .sizeEnd = 0.08f,
                    .floorY = car.trackGroundY,
                });
            }
        }
    }

    // Integrate & submit billboards
    const glm::mat3 viewRot{glm::mat3{viewMatrix}};
    for (auto& p : pool_) {
        if (!p.alive) {
            continue;
        }
        p.age += safeDt;
        if (p.age >= p.life) {
            p.alive = false;
            continue;
        }
        const float t{p.age / p.life};
        if (p.kind == Kind::Spark) {
            p.vel.y -= 9.8f * safeDt;
        }
        p.pos += p.vel * safeDt;

        const float sz{glm::mix(p.sizeStart, p.sizeEnd, t)};
        const float fade{1.0f - t * t};

        bgl::core::Billboard bb{};
        bb.position = p.pos;
        bb.color = {p.color.r, p.color.g, p.color.b, p.color.a * fade};
        bb.depthTest = true;

        if (p.kind == Kind::Smoke) {
            // Keep smoke softly elevated above track surface to avoid harsh floor intersections
            bb.position.y = std::max(p.pos.y, p.floorY + 0.28f * sz);
            bb.texture = smokeTex_;
            bb.size = {sz, sz};
            bb.mode = bgl::core::BillboardMode::Spherical;
            bb.blend = bgl::core::SpriteBlendMode::Alpha;
        } else if (p.kind == Kind::Spark) {
            const glm::vec3 vCam{viewRot * p.vel};
            bb.texture = sparkTex_;
            bb.size = {sz, 0.055f};
            bb.rollRad = std::atan2(vCam.y, vCam.x);
            bb.mode = bgl::core::BillboardMode::ScreenAligned;
            bb.blend = bgl::core::SpriteBlendMode::Additive;
        } else {
            bb.texture = flameTex_;
            bb.size = {sz, sz};
            bb.mode = bgl::core::BillboardMode::Spherical;
            bb.blend = bgl::core::SpriteBlendMode::Additive;
        }
        spriteRenderer.SubmitBillboard(bb);
    }
}

} // namespace racer::render
