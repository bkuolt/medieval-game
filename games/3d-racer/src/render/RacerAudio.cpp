/**
 * @file RacerAudio.cpp
 * @brief Real-time RPM pitch modulation, tire screech, surf ambience, and event-driven SFX one-shots.
 */
#include "render/RacerAudio.hpp"
#include "core/Log.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>

namespace racer::render {

namespace {

[[nodiscard]] float SmoothStep(float e0, float e1, float x) noexcept {
    const float t{std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f)};
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

bgl::core::Result<void> RacerAudio::Initialize(bgl::audio::SoundEngine& engine, std::string_view audioDir) {
    engine_ = &engine;
    audioDir_ = std::string{audioDir};
    ready_ = engine_->IsInitialized() && std::filesystem::exists(audioDir_);
    if (!ready_) {
        BGL_LOG_WARN("RacerAudio inactive (audioInitialized={}, dir='{}')", engine_->IsInitialized(), audioDir_);
        return {};
    }

    EnsureLoop("engine", "engine_loop.wav", 0.30f * masterVol_ * engineVol_, 0.75f);
    EnsureLoop("screech", "tire_screech_loop.wav", 0.0f, 0.95f);
    EnsureLoop("scrape", "wall_scrape_loop.wav", 0.0f, 0.90f);
    EnsureLoop("boost_loop", "boost_loop.wav", 0.0f, 1.0f);
    EnsureLoop("curb", "curb_rumble_loop.wav", 0.0f, 0.90f);
    EnsureLoop("wind", "wind_rush_loop.wav", 0.0f, 1.0f);
    EnsureLoop("ocean", "ocean_surf_loop.wav", 0.14f * masterVol_ * sfxVol_, 1.0f);
    EnsureLoop("rain", "rain_loop.wav", 0.0f, 1.0f);
    EnsureLoop("slipstream", "slipstream_loop.wav", 0.0f, 1.0f);
    EnsureLoop("tunnel", "tunnel_ambience_loop.wav", 0.0f, 1.0f);
    BGL_LOG_INFO("RacerAudio initialized from '{}'.", audioDir_);
    return {};
}

void RacerAudio::EnsureLoop(std::string_view id, std::string_view filename, float volume, float pitch) {
    if (!ready_ || !engine_) {
        return;
    }
    const std::string path{(std::filesystem::path{audioDir_} / filename).string()};
    if (!std::filesystem::is_regular_file(path)) {
        return;
    }
    if (!engine_->IsPlaying(id)) {
        (void)engine_->PlaySound2D(id, path, true, volume, pitch);
    }
}

void RacerAudio::PlayOneShot(std::string_view id, std::string_view filename, float volume, float pitch) {
    if (!ready_ || !engine_) {
        return;
    }
    const std::string path{(std::filesystem::path{audioDir_} / filename).string()};
    if (!std::filesystem::is_regular_file(path)) {
        return;
    }
    (void)engine_->PlaySound2D(id, path, false, volume * masterVol_, pitch);
}

void RacerAudio::PlayThunder() {
    PlayOneShot("thunder", "thunder_crack.wav", 0.65f * sfxVol_, 0.96f);
}

void RacerAudio::SetVolumes(float master, float engine, float sfx, float ui) noexcept {
    masterVol_ = std::clamp(master, 0.0f, 2.0f);
    engineVol_ = std::clamp(engine, 0.0f, 2.0f);
    sfxVol_ = std::clamp(sfx, 0.0f, 2.0f);
    uiVol_ = std::clamp(ui, 0.0f, 2.0f);
}

void RacerAudio::Update(const sim::ArcadeCarState& car, const sim::RaceSessionState& session,
                        std::span<const sim::SimEvent> events, float throttleInput, bool paused, bool isRain,
                        bool hasOcean, std::span<const glm::vec3> rivalPositions, float dt) {
    if (!ready_ || !engine_ || dt <= 0.0f) {
        return;
    }
    const float safeDt{std::min(dt, 0.05f)};
    if (paused) {
        engine_->SetVolume("engine", 0.06f * masterVol_ * engineVol_);
        engine_->SetVolume("screech", 0.0f);
        engine_->SetVolume("scrape", 0.0f);
        engine_->SetVolume("boost_loop", 0.0f);
        engine_->SetVolume("curb", 0.0f);
        engine_->SetVolume("wind", 0.0f);
        engine_->SetVolume("ocean", 0.0f);
        engine_->SetVolume("rain", 0.0f);
        engine_->SetVolume("slipstream", 0.0f);
        engine_->SetVolume("tunnel", 0.0f);
        return;
    }

    auto dec = [safeDt](float& cd) { cd = std::max(0.0f, cd - safeDt); };
    dec(gearShiftCd_);
    dec(wallImpactCd_);
    dec(boostIgniteCd_);
    dec(exitBoostCd_);
    dec(boostPadCd_);
    dec(wrongWayCd_);
    dec(rivalWhooshCd_);
    dec(engineDuckTimer_);

    // 1. One-shot event triggers
    for (const auto& ev : events) {
        switch (ev.type) {
        case sim::SimEventType::CountdownTick:
            PlayOneShot("cd_tick", "countdown_beep.wav", 0.55f * uiVol_);
            break;
        case sim::SimEventType::CountdownGo:
            PlayOneShot("cd_go", "countdown_go.wav", 0.72f * uiVol_);
            break;
        case sim::SimEventType::StartBoost:
            PlayOneShot("start_boost", "start_boost.wav", 0.78f * sfxVol_);
            break;
        case sim::SimEventType::GearShift:
            if (gearShiftCd_ <= 0.0f) {
                gearShiftCd_ = 0.25f;
                PlayOneShot("gear", "gear_shift.wav", 0.30f * sfxVol_, 0.92f + 0.04f * static_cast<float>(ev.intVal));
                PlayOneShot("exh_pop", "exhaust_pop.wav", 0.28f * sfxVol_, 0.95f + 0.05f * static_cast<float>(ev.intVal));
            }
            break;
        case sim::SimEventType::ThrottleLiftPop:
            PlayOneShot("flutter", "turbo_flutter.wav", 0.44f * sfxVol_, 1.0f);
            PlayOneShot("exh_pop", "exhaust_pop.wav", 0.38f * sfxVol_, 1.04f);
            break;
        case sim::SimEventType::NearMiss:
            PlayOneShot("nm_whoosh", "near_miss_whoosh.wav", 0.62f * sfxVol_, 1.0f);
            break;
        case sim::SimEventType::PuddleSplash:
            PlayOneShot("splash", "puddle_splash.wav", 0.56f * sfxVol_, 1.0f);
            break;
        case sim::SimEventType::DestructibleHit:
            PlayOneShot("debris", "rubber_debris.wav", 0.50f * sfxVol_, 1.0f);
            break;
        case sim::SimEventType::OverdriveIgnite:
            PlayOneShot("boost_ig", "boost_ignite.wav", 0.85f * sfxVol_, 1.18f);
            break;
        case sim::SimEventType::BoostIgnite:
            if (boostIgniteCd_ <= 0.0f) {
                boostIgniteCd_ = 0.25f;
                engineDuckTimer_ = 0.25f;
                PlayOneShot("boost_ig", "boost_ignite.wav", 0.75f * sfxVol_);
            }
            break;
        case sim::SimEventType::ExitBoost:
            if (exitBoostCd_ <= 0.0f) {
                exitBoostCd_ = 0.20f;
                if (ev.intVal >= 3) {
                    PlayOneShot("eb", "exit_boost_ultra.wav", 0.72f * sfxVol_);
                } else if (ev.intVal == 2) {
                    PlayOneShot("eb", "exit_boost_super.wav", 0.64f * sfxVol_);
                } else {
                    PlayOneShot("eb", "exit_boost_mini.wav", 0.56f * sfxVol_);
                }
            }
            break;
        case sim::SimEventType::DriftBank:
            if (ev.value0 >= 150.0f) {
                PlayOneShot("dbank", "drift_bank.wav", 0.52f * uiVol_);
            }
            break;
        case sim::SimEventType::DriftSwitch:
            PlayOneShot("dsw", "checkpoint_split.wav", 0.50f * uiVol_, 1.0f + 0.08f * static_cast<float>(ev.intVal));
            break;
        case sim::SimEventType::CloseWallBonus:
        case sim::SimEventType::CurbBonus:
            PlayOneShot("bonus", "ui_confirm.wav", 0.44f * uiVol_, 1.15f);
            break;
        case sim::SimEventType::ComboLost:
            PlayOneShot("clost", "combo_lost.wav", 0.62f * sfxVol_);
            break;
        case sim::SimEventType::WallHardImpact:
            if (wallImpactCd_ <= 0.0f) {
                wallImpactCd_ = 0.35f;
                PlayOneShot("wimp", "wall_impact.wav", 0.75f * sfxVol_);
            }
            break;
        case sim::SimEventType::BoostPad:
            if (boostPadCd_ <= 0.0f) {
                boostPadCd_ = 0.50f;
                PlayOneShot("bpad", "boost_pad.wav", 0.72f * sfxVol_);
            }
            break;
        case sim::SimEventType::CheckpointSplit:
            PlayOneShot("split", "checkpoint_split.wav", 0.55f * uiVol_, (ev.value0 <= 0.0f) ? 1.12f : 0.94f);
            break;
        case sim::SimEventType::LapComplete:
            PlayOneShot("lap", "lap_complete.wav", 0.72f * uiVol_);
            break;
        case sim::SimEventType::RaceFinish:
            PlayOneShot("fin", "new_record.wav", 0.80f * uiVol_);
            break;
        case sim::SimEventType::CarBump:
            if (wallImpactCd_ <= 0.0f) {
                wallImpactCd_ = 0.25f;
                PlayOneShot("cbump", "car_bump.wav", 0.72f * sfxVol_);
            }
            break;
        case sim::SimEventType::AirborneLand:
            PlayOneShot("land", "landing_thud.wav", 0.78f * sfxVol_);
            break;
        default:
            break;
        }
    }

    if (session.wrongWay && wrongWayCd_ <= 0.0f) {
        wrongWayCd_ = 0.80f;
        PlayOneShot("ww", "wrong_way_beep.wav", 0.52f * uiVol_);
    }

    // 2. Continuous EMA-smoothed 2D loops
    const float ema{1.0f - std::exp(-safeDt / 0.04f)};
    const bool boostOn{car.boostActive || car.boostPadTimer > 0.0f};
    const float targetPitch{(0.70f + 1.18f * car.rpm01 + (boostOn ? 0.14f : 0.0f)) *
                            (car.inTunnel ? 1.22f : 1.0f)};
    const float duck{(engineDuckTimer_ > 0.0f) ? 0.85f : 1.0f};
    const float targetEngVol{(0.34f + 0.32f * std::clamp(throttleInput, 0.0f, 1.0f) + (boostOn ? 0.12f : 0.0f)) * duck};

    smoothPitch_ = glm::mix(smoothPitch_, targetPitch, ema);
    smoothEngVol_ = glm::mix(smoothEngVol_, targetEngVol, ema);
    engine_->SetPitch("engine", smoothPitch_);
    engine_->SetVolume("engine", smoothEngVol_ * masterVol_ * engineVol_);

    const float absSlip{std::abs(car.slipAngleDeg)};
    const float screechVol{
        (absSlip > 12.0f) ? (SmoothStep(12.0f, 28.0f, absSlip) * std::clamp(car.speedKmh / 140.0f, 0.0f, 1.0f) * 0.58f)
                          : 0.0f};
    engine_->SetVolume("screech", screechVol * masterVol_ * sfxVol_);
    engine_->SetPitch("screech", 0.92f + 0.20f * std::clamp(absSlip / 40.0f, 0.0f, 1.0f));

    const float scrapeVol{car.inWallSlide ? std::clamp(car.speedKmh / 180.0f, 0.15f, 0.62f) : 0.0f};
    engine_->SetVolume("scrape", scrapeVol * masterVol_ * sfxVol_);
    engine_->SetPitch("scrape", 0.85f + 0.35f * std::clamp(car.speedKmh / 240.0f, 0.0f, 1.0f));

    engine_->SetVolume("boost_loop", (boostOn ? 0.50f : 0.0f) * masterVol_ * sfxVol_);

    const float curbVol{(car.onCurb && car.speedKmh > 25.0f) ? std::clamp(car.speedKmh / 160.0f, 0.10f, 0.42f) : 0.0f};
    engine_->SetVolume("curb", curbVol * masterVol_ * sfxVol_);
    engine_->SetPitch("curb", 0.75f + 0.55f * std::clamp(car.speedKmh / 240.0f, 0.0f, 1.0f));

    const float windVol{(car.speedKmh > 140.0f) ? (SmoothStep(140.0f, 295.0f, car.speedKmh) * 0.30f) : 0.0f};
    engine_->SetVolume("wind", windVol * masterVol_ * sfxVol_);

    // Subtle coastal surf ambience (disabled on ocean-less tracks like Canyon)
    const float coastalFactor{1.0f - SmoothStep(4.0f, 16.0f, car.trackGroundY) * 0.65f};
    const float oceanVol{hasOcean ? (0.14f * coastalFactor * masterVol_ * sfxVol_) : 0.0f};
    engine_->SetVolume("ocean", oceanVol);

    // Rain storm loop & slipstream whoosh loop
    engine_->SetVolume("rain", (isRain ? 0.34f : 0.0f) * masterVol_ * sfxVol_);
    engine_->SetVolume("slipstream", car.slipstreamStrength * 0.38f * masterVol_ * sfxVol_);
    engine_->SetPitch("slipstream", 0.88f + 0.35f * car.slipstreamStrength);
    engine_->SetVolume("tunnel", (car.inTunnel ? 0.36f : 0.0f) * masterVol_ * sfxVol_);

    // 3D spatial rival pass-by audio for the 2 closest rivals
    if (!rivalPositions.empty() && rivalWhooshCd_ <= 0.0f) {
        const std::string passPath{(std::filesystem::path{audioDir_} / "wind_rush_loop.wav").string()};
        if (std::filesystem::is_regular_file(passPath)) {
            int played{0};
            for (const glm::vec3& rp : rivalPositions) {
                const float d{glm::distance(car.worldPos, rp)};
                if (d < 16.0f && played < 2) {
                    const std::string id{std::format("rival3d_{}", played)};
                    (void)engine_->PlaySound3D(id, passPath, rp, false);
                    engine_->SetVolume(id, 0.28f * masterVol_ * sfxVol_);
                    engine_->SetPitch(id, 1.15f);
                    ++played;
                }
            }
            if (played > 0) {
                rivalWhooshCd_ = 1.2f;
            }
        }
    }
}

void RacerAudio::StopAllLoops() noexcept {
    if (!engine_) {
        return;
    }
    for (const char* id : {"engine", "screech", "scrape", "boost_loop", "curb", "wind", "ocean", "rain", "slipstream"}) {
        engine_->StopSound(id);
    }
}

void RacerAudio::Shutdown() {
    StopAllLoops();
    engine_ = nullptr;
    ready_ = false;
}

} // namespace racer::render
