/**
 * @file RacerVfx.cpp
 * @brief Emits velocity-stretched HDR sparks, nitro plasma, rain spray, airborne shockwaves, and slipstream lines
 *        into 16k Additive GpuParticleSystem + dense tire smoke/dust/ambient into 6k Alpha-Blend GpuParticleSystem.
 */
#include "render/RacerVfx.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace racer::render {

namespace {

glm::vec3 NodeWorldPos(const std::shared_ptr<bgl::scene::SceneNode>& node, const glm::vec3& fallback) noexcept {
    if (!node) {
        return fallback;
    }
    return glm::vec3{node->worldTransform[3]};
}

} // namespace

void RacerVfx::Initialize() {
    haloTex_ = bgl::core::SpriteTexture::CreateRadialGlow(64, {1.0f, 1.0f, 1.0f, 0.85f}, false);
    addBatch_.reserve(512);
    smokeBatch_.reserve(256);
    Clear();
}

void RacerVfx::Clear() noexcept {
    addBatch_.clear();
    smokeBatch_.clear();
    smokeAccum_ = 0.0f;
    sparkAccum_ = 0.0f;
    flameAccum_ = 0.0f;
    sprayAccum_ = 0.0f;
    slipAccum_ = 0.0f;
    ambientAccum_ = 0.0f;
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

void RacerVfx::UpdateAndEmit(bgl::gpu::GpuParticleSystem& additiveGpu, bgl::gpu::GpuParticleSystem& smokeGpu,
                             bgl::gpu::SpriteRenderer& spriteRenderer, const sim::ArcadeCarState& car,
                             const CarVisualRig& rig, std::span<const sim::SimEvent> events, bool isRain, bool isNight,
                             std::string_view biome, std::span<const glm::vec3> waterfallPositions, float dt) {
    if (dt <= 0.0f) {
        return;
    }
    const float safeDt{std::min(dt, 0.05f)};
    addBatch_.clear();
    smokeBatch_.clear();

    const glm::vec3 carFwd{std::sin(car.yawRad), 0.0f, -std::cos(car.yawRad)};
    const glm::vec3 carRight{std::cos(car.yawRad), 0.0f, std::sin(car.yawRad)};
    const glm::vec3 smokeRL{NodeWorldPos(rig.smokeRL, car.worldPos - carFwd * 1.4f - carRight * 0.83f)};
    const glm::vec3 smokeRR{NodeWorldPos(rig.smokeRR, car.worldPos - carFwd * 1.4f + carRight * 0.83f)};
    const glm::vec3 wheelFL{NodeWorldPos(rig.wheelFL, car.worldPos + carFwd * 1.31f - carRight * 0.83f)};
    const glm::vec3 wheelFR{NodeWorldPos(rig.wheelFR, car.worldPos + carFwd * 1.31f + carRight * 0.83f)};
    const glm::vec3 exhL{NodeWorldPos(rig.flameL ? rig.flameL : rig.exhaustL,
                                      car.worldPos - carFwd * 2.22f - carRight * 0.46f)};
    const glm::vec3 exhR{NodeWorldPos(rig.flameR ? rig.flameR : rig.exhaustR,
                                      car.worldPos - carFwd * 2.22f + carRight * 0.46f)};

    // 1. Event-driven bursts (Impacts, CarBump, BoostPad ring, AirborneLand shockwave, Backfire, Splash, Fireworks)
    for (const auto& ev : events) {
        if (ev.type == sim::SimEventType::GearShift || ev.type == sim::SimEventType::StartBoost ||
            ev.type == sim::SimEventType::ExitBoost || ev.type == sim::SimEventType::ThrottleLiftPop ||
            ev.type == sim::SimEventType::OverdriveIgnite) {
            backfireTimer_ = std::max(backfireTimer_, (ev.type == sim::SimEventType::OverdriveIgnite) ? 0.35f : 0.22f);
        } else if (ev.type == sim::SimEventType::PuddleSplash) {
            for (const glm::vec3& wp : {wheelFL, wheelFR}) {
                for (int i{0}; i < 14; ++i) {
                    const float sideSgn{(i % 2 == 0) ? -1.0f : 1.0f};
                    const glm::vec3 vel{-carFwd * (4.0f + 5.0f * NextRand01()) +
                                        carRight * (sideSgn * (3.5f + 4.5f * NextRand01())) +
                                        glm::vec3{0.0f, 3.2f + 4.0f * NextRand01(), 0.0f}};
                    addBatch_.push_back(bgl::gpu::GpuParticle{
                        .posSize = {wp.x, car.trackGroundY + 0.14f, wp.z, 0.30f},
                        .velLife = {vel.x, vel.y, vel.z, 0.42f},
                        .color = {0.86f, 0.94f, 1.02f, 0.50f},
                        .params = {0.42f, 1.1f, 1.2f, car.trackGroundY + 0.04f},
                        .misc = {2.0f, NextRand01() * 6.28f, (NextRand01() - 0.5f) * 2.0f, 0.4f},
                    });
                }
            }
        } else if (ev.type == sim::SimEventType::RaceFinish) {
            for (int i{0}; i < 48; ++i) {
                const float ang{(static_cast<float>(i) / 48.0f) * glm::two_pi<float>()};
                const glm::vec3 vel{std::cos(ang) * (8.0f + 6.0f * NextRand01()), 10.0f + 8.0f * NextRand01(),
                                    std::sin(ang) * (8.0f + 6.0f * NextRand01())};
                const glm::vec4 col{(i % 3 == 0) ? glm::vec4{3.2f, 0.8f, 1.6f, 0.95f}
                                                 : ((i % 3 == 1) ? glm::vec4{0.4f, 2.8f, 3.6f, 0.95f}
                                                                 : glm::vec4{3.6f, 2.8f, 0.4f, 0.95f})};
                addBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {car.worldPos.x, car.worldPos.y + 3.5f, car.worldPos.z, 0.34f},
                    .velLife = {vel.x, vel.y, vel.z, 1.2f},
                    .color = col,
                    .params = {1.2f, 0.65f, 1.1f, car.trackGroundY + 0.05f},
                });
            }
        } else if (ev.type == sim::SimEventType::WallHardImpact || ev.type == sim::SimEventType::WallSoftScrape ||
                   ev.type == sim::SimEventType::CarBump) {
            const int burst{(ev.type == sim::SimEventType::WallSoftScrape) ? 6 : 28};
            const glm::vec3 origin{(car.d >= 0.0f) ? smokeRR : smokeRL};
            for (int i{0}; i < burst; ++i) {
                const glm::vec3 vel{-carFwd * (10.0f + 14.0f * NextRand01()) +
                                    carRight * ((NextRand01() - 0.5f) * 9.0f) +
                                    glm::vec3{0.0f, 2.0f + 5.5f * NextRand01(), 0.0f}};
                const float life{0.24f + 0.26f * NextRand01()};
                addBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {origin.x, origin.y + 0.28f, origin.z, 0.026f + 0.018f * NextRand01()},
                    .velLife = {vel.x, vel.y, vel.z, life},
                    .color = {4.2f, 1.85f, 0.42f, 1.0f},
                    .params = {life, 1.35f, 0.6f, car.trackGroundY + 0.04f},
                    .misc = {1.0f, 0.0f, 0.0f, 1.0f},
                });
            }
        } else if (ev.type == sim::SimEventType::BoostPad) {
            // Cyan shock-ring burst
            for (int i{0}; i < 24; ++i) {
                const float ang{(static_cast<float>(i) / 24.0f) * glm::two_pi<float>()};
                const glm::vec3 dir{std::cos(ang), 0.18f, std::sin(ang)};
                const float life{0.34f};
                addBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {car.worldPos.x, car.trackGroundY + 0.22f, car.worldPos.z, 0.32f},
                    .velLife = {dir.x * 11.0f, dir.y * 4.0f, dir.z * 11.0f, life},
                    .color = {0.45f, 2.8f, 4.0f, 0.95f},
                    .params = {life, 0.1f, 2.2f, car.trackGroundY + 0.05f},
                });
            }
        } else if (ev.type == sim::SimEventType::AirborneLand) {
            // Landing radial dust + spark shockwave
            for (int i{0}; i < 22; ++i) {
                const float ang{(static_cast<float>(i) / 22.0f) * glm::two_pi<float>()};
                const glm::vec3 dir{std::cos(ang), 0.22f, std::sin(ang)};
                const float life{0.48f};
                smokeBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {car.worldPos.x + dir.x * 1.1f, car.trackGroundY + 0.15f, car.worldPos.z + dir.z * 1.1f,
                                0.85f},
                    .velLife = {dir.x * 6.5f, 1.4f, dir.z * 6.5f, life},
                    .color = {0.88f, 0.86f, 0.82f, 0.55f},
                    .params = {life, -0.08f, 2.0f, car.trackGroundY + 0.05f},
                });
                addBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {car.worldPos.x + dir.x * 0.9f, car.trackGroundY + 0.12f, car.worldPos.z + dir.z * 0.9f,
                                0.16f},
                    .velLife = {dir.x * 9.5f, 2.4f, dir.z * 9.5f, 0.26f},
                    .color = {3.8f, 2.0f, 0.55f, 1.0f},
                    .params = {0.26f, 1.2f, 1.0f, car.trackGroundY + 0.04f},
                });
            }
        }
    }

    // 2. Micro-slip screech haze (|slip| in [5.5, 13 deg]) + Drift smoke + sparks
    const bool microSlip{!car.isAirborne && car.speedKmh > 65.0f &&
                         ((std::abs(car.slipAngleDeg) >= 5.5f && std::abs(car.slipAngleDeg) <= 13.0f) ||
                          car.isBraking)};
    if (microSlip) {
        slipAccum_ += safeDt * 28.0f;
        while (slipAccum_ >= 1.0f) {
            slipAccum_ -= 1.0f;
            for (const glm::vec3& origin : {smokeRL, smokeRR}) {
                smokeBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {origin.x, std::max(origin.y, car.trackGroundY + 0.14f), origin.z, 0.42f},
                    .velLife = {-carFwd.x * 2.5f, 0.65f, -carFwd.z * 2.5f, 0.36f},
                    .color = isRain ? glm::vec4{0.82f, 0.90f, 1.0f, 0.24f} : glm::vec4{0.88f, 0.89f, 0.92f, 0.20f},
                    .params = {0.36f, -0.05f, 1.2f, car.trackGroundY + 0.10f},
                });
            }
        }
    }

    const bool drifting{!car.isAirborne &&
                        (car.driftState == sim::DriftState::ActiveDrift || std::abs(car.slipAngleDeg) > 13.0f) &&
                        car.speedKmh > 55.0f};
    if (drifting) {
        const float driftInt{std::clamp(std::abs(car.slipAngleDeg) / 36.0f, 0.35f, 1.0f)};
        smokeAccum_ += safeDt * (90.0f * driftInt);
        while (smokeAccum_ >= 1.0f) {
            smokeAccum_ -= 1.0f;
            const std::array<glm::vec3, 2> rearPos{smokeRL, smokeRR};
            for (size_t ri{0}; ri < 2u; ++ri) {
                const glm::vec3& origin{rearPos[ri]};
                // Wheel-load-weighted smoke: outside loaded rear tire smokes much denser than unloaded inside tire!
                const float loadWeight{std::clamp(car.wheelLoadN[2u + ri] / 4200.0f, 0.35f, 1.65f)};
                const float life{0.55f + 0.38f * NextRand01()};
                const glm::vec3 vel{-carFwd * (2.5f + 3.5f * NextRand01()) +
                                    carRight * ((NextRand01() - 0.5f) * 2.2f) +
                                    glm::vec3{0.0f, 1.0f + 1.1f * NextRand01(), 0.0f}};
                const glm::vec4 smokeCol{(biome == "canyon")
                                             ? glm::vec4{0.82f, 0.66f, 0.52f, 0.44f * driftInt * loadWeight}
                                             : glm::vec4{0.92f, 0.94f, 0.96f, 0.48f * driftInt * loadWeight}};
                smokeBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {origin.x + (NextRand01() - 0.5f) * 0.24f, std::max(origin.y, car.trackGroundY + 0.18f),
                                origin.z + (NextRand01() - 0.5f) * 0.24f, (0.68f + 0.48f * NextRand01()) * (0.75f + 0.25f * loadWeight)},
                    .velLife = {vel.x, vel.y, vel.z, life},
                    .color = smokeCol,
                    .params = {life, -0.10f, 1.3f, car.trackGroundY + 0.15f},
                    .misc = {0.0f, NextRand01() * 6.28f, (NextRand01() - 0.5f) * 1.4f, 0.7f},
                });
            }
        }

        sparkAccum_ += safeDt * (90.0f * driftInt);
        while (sparkAccum_ >= 1.0f) {
            sparkAccum_ -= 1.0f;
            const glm::vec3& origin{(NextRand01() < 0.5f) ? smokeRL : smokeRR};
            const float life{0.20f + 0.18f * NextRand01()};
            const glm::vec3 vel{-carFwd * (10.0f + 11.0f * NextRand01()) +
                                carRight * ((NextRand01() - 0.5f) * 5.8f) +
                                glm::vec3{0.0f, 1.4f + 3.2f * NextRand01(), 0.0f}};
            addBatch_.push_back(bgl::gpu::GpuParticle{
                .posSize = {origin.x, origin.y + 0.12f, origin.z, 0.024f + 0.014f * NextRand01()},
                .velLife = {vel.x, vel.y, vel.z, life},
                .color = {4.0f, 1.65f, 0.35f, 1.0f},
                .params = {life, 1.35f, 0.45f, car.trackGroundY + 0.04f},
                .misc = {1.0f, 0.0f, 0.0f, 1.0f},
            });
        }
    }

    // 2b. High-speed carbon brake dust & occasional orange brake sparks
    if (!car.isAirborne && car.isBraking && car.speedKmh > 175.0f && car.brakeHeat01 > 0.65f) {
        for (const glm::vec3& wp : {wheelFL, wheelFR}) {
            if (NextRand01() < safeDt * 24.0f) {
                smokeBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {wp.x, car.trackGroundY + 0.24f, wp.z, 0.36f},
                    .velLife = {-carFwd.x * 4.5f, 0.4f, -carFwd.z * 4.5f, 0.35f},
                    .color = {0.22f, 0.21f, 0.20f, 0.32f},
                    .params = {0.35f, 0.05f, 1.8f, car.trackGroundY + 0.08f},
                    .misc = {0.0f, NextRand01() * 6.28f, 1.1f, 0.4f},
                });
            }
            if (NextRand01() < safeDt * 18.0f) {
                addBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {wp.x, car.trackGroundY + 0.18f, wp.z, 0.040f},
                    .velLife = {-carFwd.x * 12.0f + (NextRand01() - 0.5f) * 3.0f, 0.9f + NextRand01() * 1.8f,
                                -carFwd.z * 12.0f + (NextRand01() - 0.5f) * 3.0f, 0.18f},
                    .color = {4.4f, 1.7f, 0.3f, 0.95f},
                    .params = {0.18f, 1.4f, 0.6f, car.trackGroundY + 0.04f},
                    .misc = {1.0f, 0.0f, 0.0f, 1.0f},
                });
            }
        }
    }

    // 2c. Gravel / runoff dust & kicked-up pebbles (typeId=4)
    if (!car.isAirborne && std::abs(car.d) > 6.7f && car.speedKmh > 40.0f) {
        const glm::vec3& edgeWheel{(car.d >= 0.0f) ? smokeRR : smokeRL};
        if (NextRand01() < safeDt * 45.0f) {
            smokeBatch_.push_back(bgl::gpu::GpuParticle{
                .posSize = {edgeWheel.x, car.trackGroundY + 0.22f, edgeWheel.z, 0.62f + 0.35f * NextRand01()},
                .velLife = {-carFwd.x * 3.8f, 0.8f + NextRand01() * 1.1f, -carFwd.z * 3.8f, 0.55f},
                .color = {0.48f, 0.39f, 0.28f, 0.38f},
                .params = {0.55f, 0.15f, 1.4f, car.trackGroundY + 0.08f},
                .misc = {0.0f, NextRand01() * 6.28f, (NextRand01() - 0.5f) * 2.0f, 0.65f},
            });
            addBatch_.push_back(bgl::gpu::GpuParticle{
                .posSize = {edgeWheel.x, car.trackGroundY + 0.16f, edgeWheel.z, 0.08f + 0.06f * NextRand01()},
                .velLife = {-carFwd.x * 6.5f + (NextRand01() - 0.5f) * 3.5f, 2.2f + NextRand01() * 2.8f,
                            -carFwd.z * 6.5f + (NextRand01() - 0.5f) * 3.5f, 0.48f},
                .color = {0.32f, 0.26f, 0.20f, 0.95f},
                .params = {0.48f, 1.4f, 0.5f, car.trackGroundY + 0.04f},
                .misc = {4.0f, NextRand01() * 6.28f, (NextRand01() - 0.5f) * 8.0f, 0.0f},
            });
        }
    }

    // 3. Exhaust Nitro Plasma Jets / Backfire (Additive velocity-stretched streaks)
    const bool nitroOn{car.boostActive || car.boostPadTimer > 0.0f};
    if (backfireTimer_ > 0.0f) {
        backfireTimer_ = std::max(0.0f, backfireTimer_ - safeDt);
    }
    if (nitroOn || backfireTimer_ > 0.0f) {
        flameAccum_ += safeDt * (nitroOn ? 140.0f : 70.0f);
        while (flameAccum_ >= 1.0f) {
            flameAccum_ -= 1.0f;
            const glm::vec4 col{car.isOverdrive
                                    ? glm::vec4{1.65f, 0.65f, 4.8f, 0.95f}
                                    : (nitroOn ? glm::vec4{0.45f, 2.8f, 4.6f, 0.95f}
                                               : glm::vec4{4.2f, 1.45f, 0.25f, 0.95f})};
            for (const glm::vec3& origin : {exhL, exhR}) {
                const float life{nitroOn ? 0.09f : 0.065f};
                const glm::vec3 vel{-carFwd * (nitroOn ? 18.0f : 9.5f) +
                                    carRight * ((NextRand01() - 0.5f) * 1.2f) + glm::vec3{0.0f, 0.2f, 0.0f}};
                addBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {origin.x, origin.y, origin.z, nitroOn ? 0.26f : 0.20f},
                    .velLife = {vel.x, vel.y, vel.z, life},
                    .color = col,
                    .params = {life, 0.0f, 1.5f, car.trackGroundY + 0.05f},
                    .misc = {3.0f, 0.0f, 0.0f, 1.0f},
                });
            }
        }
    }

    // 4. Slipstream air ribbons around car hood/roof
    if (car.slipstreamStrength > 0.2f) {
        slipAccum_ += safeDt * (45.0f * car.slipstreamStrength);
        while (slipAccum_ >= 1.0f) {
            slipAccum_ -= 1.0f;
            const float side{(NextRand01() - 0.5f) * 2.1f};
            const glm::vec3 spawnPos{car.worldPos + carFwd * 3.5f + carRight * side +
                                     glm::vec3{0.0f, 0.55f + 0.65f * NextRand01(), 0.0f}};
            addBatch_.push_back(bgl::gpu::GpuParticle{
                .posSize = {spawnPos.x, spawnPos.y, spawnPos.z, 0.12f},
                .velLife = {-carFwd.x * 22.0f, -0.3f, -carFwd.z * 22.0f, 0.22f},
                .color = {1.35f, 1.85f, 2.35f, 0.65f},
                .params = {0.22f, 0.0f, 0.5f, car.trackGroundY + 0.05f},
            });
        }
    }

    // 5. Rain wheel spray off all 4 wheels + subtle ambient biome dust/pollen
    if (isRain && !car.isAirborne && car.speedKmh > 45.0f) {
        sprayAccum_ += safeDt * std::clamp(car.speedKmh * 0.45f, 15.0f, 95.0f);
        while (sprayAccum_ >= 1.0f) {
            sprayAccum_ -= 1.0f;
            for (const glm::vec3& wp : {wheelFL, wheelFR, smokeRL, smokeRR}) {
                const float life{0.28f + 0.16f * NextRand01()};
                const glm::vec3 vel{-carFwd * (6.0f + 5.0f * NextRand01()) +
                                    carRight * ((NextRand01() - 0.5f) * 2.5f) +
                                    glm::vec3{0.0f, 1.8f + 2.2f * NextRand01(), 0.0f}};
                addBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {wp.x, car.trackGroundY + 0.12f, wp.z, 0.18f},
                    .velLife = {vel.x, vel.y, vel.z, life},
                    .color = {0.85f, 0.92f, 0.98f, 0.38f},
                    .params = {life, 0.85f, 1.4f, car.trackGroundY + 0.05f},
                    .misc = {2.0f, NextRand01() * 6.28f, (NextRand01() - 0.5f) * 1.5f, 0.4f},
                });
            }
            // Wide illuminated diffuser mist wake plume behind car
            if (car.speedKmh > 55.0f && NextRand01() < 0.45f) {
                const glm::vec3 midRear{0.5f * (exhL + exhR) + carRight * ((NextRand01() - 0.5f) * 1.1f)};
                const float mistLife{0.42f + 0.22f * NextRand01()};
                smokeBatch_.push_back(bgl::gpu::GpuParticle{
                    .posSize = {midRear.x, car.trackGroundY + 0.45f, midRear.z, 0.78f + 0.45f * NextRand01()},
                    .velLife = {-carFwd.x * 4.5f, 0.6f + 0.7f * NextRand01(), -carFwd.z * 4.5f, mistLife},
                    .color = {0.85f, 0.88f, 0.92f, 0.18f},
                    .params = {mistLife, -0.05f, 1.6f, car.trackGroundY + 0.15f},
                    .misc = {2.0f, NextRand01() * 6.28f, (NextRand01() - 0.5f) * 1.0f, 0.6f},
                });
            }
        }
    }

    // Ambient biome floating pollen / canyon dust
    ambientAccum_ += safeDt * 18.0f;
    while (ambientAccum_ >= 1.0f) {
        ambientAccum_ -= 1.0f;
        const glm::vec3 spawnPos{car.worldPos + carFwd * (8.0f + 28.0f * NextRand01()) +
                                 carRight * ((NextRand01() - 0.5f) * 22.0f) +
                                 glm::vec3{0.0f, 0.8f + 4.0f * NextRand01(), 0.0f}};
        const glm::vec4 col{(biome == "canyon") ? glm::vec4{0.92f, 0.72f, 0.48f, 0.32f}
                                                : glm::vec4{0.98f, 0.96f, 0.80f, 0.28f}};
        smokeBatch_.push_back(bgl::gpu::GpuParticle{
            .posSize = {spawnPos.x, spawnPos.y, spawnPos.z, 0.14f + 0.12f * NextRand01()},
            .velLife = {(NextRand01() - 0.5f) * 1.4f, 0.15f, (NextRand01() - 0.5f) * 1.4f, 1.8f},
            .color = col,
            .params = {1.8f, 0.02f, 0.35f, car.trackGroundY + 0.1f},
        });
    }

    // 5b. Waterfall base mist & sparkling spray
    for (const glm::vec3& wfPos : waterfallPositions) {
        if (glm::distance(car.worldPos, wfPos) < 260.0f) {
            const glm::vec3 basePos{wfPos.x, wfPos.y + 0.5f, wfPos.z};
            const float life{1.15f + 0.45f * NextRand01()};
            smokeBatch_.push_back(bgl::gpu::GpuParticle{
                .posSize = {basePos.x + (NextRand01() - 0.5f) * 5.0f, basePos.y + NextRand01() * 1.6f,
                            basePos.z + (NextRand01() - 0.5f) * 5.0f, 1.8f + 1.2f * NextRand01()},
                .velLife = {(NextRand01() - 0.5f) * 2.2f, 1.8f + 1.6f * NextRand01(), (NextRand01() - 0.5f) * 2.2f,
                            life},
                .color = {0.90f, 0.96f, 1.0f, 0.36f},
                .params = {life, -0.04f, 1.8f, basePos.y},
            });
            addBatch_.push_back(bgl::gpu::GpuParticle{
                .posSize = {basePos.x + (NextRand01() - 0.5f) * 4.2f, basePos.y + 0.35f,
                            basePos.z + (NextRand01() - 0.5f) * 4.2f, 0.22f},
                .velLife = {(NextRand01() - 0.5f) * 4.5f, 3.2f + 2.8f * NextRand01(), (NextRand01() - 0.5f) * 4.5f,
                            0.55f},
                .color = {0.95f, 1.25f, 1.45f, 0.55f},
                .params = {0.55f, 0.85f, 0.9f, wfPos.y},
            });
        }
    }

    if (!addBatch_.empty() && additiveGpu.IsInitialized()) {
        additiveGpu.Emit(addBatch_);
    }
    if (!smokeBatch_.empty() && smokeGpu.IsInitialized()) {
        smokeGpu.Emit(smokeBatch_);
    }

    // 6. Soft subtle SpriteRenderer halos for taillight & headlight glow accents (no bumper whiteout!)
    if (haloTex_) {
        const glm::vec3 tailPos{NodeWorldPos(rig.taillightCenter, car.worldPos - carFwd * 2.20f + glm::vec3{0, 0.70f, 0})};
        bgl::core::Billboard tailHalo{};
        tailHalo.texture = haloTex_;
        tailHalo.position = tailPos - carFwd * 0.06f;
        tailHalo.size = car.isBraking ? glm::vec2{1.05f, 0.30f} : glm::vec2{0.82f, 0.22f};
        tailHalo.color = car.isBraking ? glm::vec4{1.45f, 0.12f, 0.10f, 0.26f} : glm::vec4{0.98f, 0.10f, 0.08f, 0.18f};
        tailHalo.mode = bgl::core::BillboardMode::Spherical;
        tailHalo.blend = bgl::core::SpriteBlendMode::Alpha;
        tailHalo.depthTest = true;
        spriteRenderer.SubmitBillboard(tailHalo);

        const glm::vec3 hlPosL{
            NodeWorldPos(rig.headlightL, car.worldPos + carFwd * 2.15f - carRight * 0.72f + glm::vec3{0, 0.62f, 0})};
        const glm::vec3 hlPosR{
            NodeWorldPos(rig.headlightR, car.worldPos + carFwd * 2.15f + carRight * 0.72f + glm::vec3{0, 0.62f, 0})};
        const float hlAlpha{isNight ? 0.36f : 0.14f};
        for (const glm::vec3& hp : {hlPosL, hlPosR}) {
            bgl::core::Billboard hlHalo{};
            hlHalo.texture = haloTex_;
            hlHalo.position = hp + carFwd * 0.08f;
            hlHalo.size = {0.95f, 0.44f};
            hlHalo.color = {1.15f, 1.35f, 1.75f, hlAlpha};
            hlHalo.mode = bgl::core::BillboardMode::Spherical;
            hlHalo.blend = bgl::core::SpriteBlendMode::Alpha;
            hlHalo.depthTest = true;
            spriteRenderer.SubmitBillboard(hlHalo);
        }
    }
}

} // namespace racer::render
