/**
 * @file RacerAudio.cpp
 * @brief 3-band RPM engine crossfade, DSP tunnel reverb, cockpit LPF, sidechain ducking, surface roll,
 *        Doppler 3D rival engines, and preloaded zero-stall SFX one-shots.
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

    // Apply initial mixing bus levels
    SetVolumes(masterVol_, engineVol_, sfxVol_, uiVol_, musicVol_);

    // Preload all one-shots into RAM (zero disk I/O during racing!)
    for (const char* f : {"countdown_beep.wav", "countdown_go.wav", "start_boost.wav", "gear_shift.wav",
                          "gear_shift_clunk.wav", "exhaust_pop.wav", "turbo_flutter.wav", "near_miss_whoosh.wav",
                          "puddle_splash.wav", "rubber_debris.wav", "boost_ignite.wav", "exit_boost_mini.wav",
                          "exit_boost_super.wav", "exit_boost_ultra.wav", "drift_bank.wav", "checkpoint_split.wav",
                          "ui_confirm.wav", "combo_lost.wav", "wall_impact.wav", "boost_pad.wav", "lap_complete.wav",
                          "new_record.wav", "car_bump.wav", "landing_thud.wav", "wrong_way_beep.wav",
                          "thunder_crack.wav", "final_lap_stinger.wav"}) {
        PreloadFile(f, f);
    }

    // Continuous 3-band crossfade engine + transmission whine + surfaces + ambience
    EnsureLoop("eng_idle", "engine_idle.wav", 0.25f, 1.0f, bgl::audio::AudioBus::Engine);
    EnsureLoop("eng_mid", "engine_mid.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Engine);
    EnsureLoop("eng_high", "engine_high.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Engine);
    EnsureLoop("tx_whine", "transmission_whine.wav", 0.0f, 0.8f, bgl::audio::AudioBus::Engine);

    EnsureLoop("screech", "tire_screech_loop.wav", 0.0f, 0.95f, bgl::audio::AudioBus::Sfx);
    EnsureLoop("scrape", "wall_scrape_loop.wav", 0.0f, 0.90f, bgl::audio::AudioBus::Sfx);
    EnsureLoop("boost_loop", "boost_loop.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Sfx);
    EnsureLoop("curb", "curb_rumble_loop.wav", 0.0f, 0.90f, bgl::audio::AudioBus::Sfx);
    EnsureLoop("roll_dry", "road_roll_dry.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Sfx);
    EnsureLoop("roll_wet", "road_roll_wet.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Sfx);
    EnsureLoop("roll_gravel", "gravel_roll.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Sfx);

    EnsureLoop("wind", "wind_rush_loop.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Ambience);
    EnsureLoop("ocean", "ocean_surf_loop.wav", 0.14f, 1.0f, bgl::audio::AudioBus::Ambience);
    EnsureLoop("rain", "rain_loop.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Ambience);
    EnsureLoop("slipstream", "slipstream_loop.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Ambience);
    EnsureLoop("tunnel", "tunnel_ambience_loop.wav", 0.0f, 1.0f, bgl::audio::AudioBus::Ambience);

    // Tracked 3D Doppler rival engines (2 closest AI cars)
    const bgl::audio::AudioSpatialParams rivalSpatial{
        .minDistance = 4.0f,
        .maxDistance = 120.0f,
        .rolloff = 1.15f,
        .dopplerFactor = 1.1f,
        .innerConeDeg = 120.0f,
        .outerConeDeg = 240.0f,
        .outerConeGain = 0.55f,
    };
    const std::string rivalPath{(std::filesystem::path{audioDir_} / "engine_mid.wav").string()};
    if (std::filesystem::is_regular_file(rivalPath)) {
        for (int i{0}; i < 2; ++i) {
            const std::string id{std::format("rival_eng_{}", i)};
            (void)engine_->PlaySound3D(id, rivalPath, glm::vec3{0.0f, -1000.0f, 0.0f}, true,
                                       bgl::audio::AudioBus::Sfx);
            engine_->SetVolume(id, 0.0f);
            engine_->SetEmitterSpatialParams(id, rivalSpatial);
        }
    }

    // Optional streaming background synth pulse (Beta-20, muteable with [M])
    const std::string bgPath{(std::filesystem::path{audioDir_} / "bg_race_pulse.wav").string()};
    if (std::filesystem::is_regular_file(bgPath)) {
        (void)engine_->CrossfadeMusic(bgPath, 0.8f, true);
        engine_->SetBusMute(bgl::audio::AudioBus::Music, musicMuted_);
    }

    finalLapPlayed_ = false;
    BGL_LOG_INFO("RacerAudio (multi-layer + DSP + preload) initialized from '{}'.", audioDir_);
    return {};
}

void RacerAudio::PreloadFile(std::string_view key, std::string_view filename) {
    if (!ready_ || !engine_) {
        return;
    }
    const std::string path{(std::filesystem::path{audioDir_} / filename).string()};
    if (std::filesystem::is_regular_file(path)) {
        (void)engine_->PreloadSound(key, path);
    }
}

void RacerAudio::EnsureLoop(std::string_view id, std::string_view filename, float volume, float pitch,
                            bgl::audio::AudioBus bus) {
    if (!ready_ || !engine_) {
        return;
    }
    const std::string path{(std::filesystem::path{audioDir_} / filename).string()};
    if (!std::filesystem::is_regular_file(path)) {
        return;
    }
    if (!engine_->IsPlaying(id)) {
        (void)engine_->PlaySound2D(id, path, true, volume, pitch, bus);
    }
}

void RacerAudio::PlayOneShot(std::string_view key, std::string_view filename, float volume, float pitch,
                             bgl::audio::AudioBus bus) {
    if (!ready_ || !engine_) {
        return;
    }
    const std::string path{(std::filesystem::path{audioDir_} / filename).string()};
    (void)engine_->PlayOneShot2D(key, path, volume, pitch, bus);
}

void RacerAudio::PlayThunder() {
    PlayOneShot("thunder_crack.wav", "thunder_crack.wav", 0.65f, 0.96f, bgl::audio::AudioBus::Ambience);
}

void RacerAudio::SetVolumes(float master, float engine, float sfx, float ui, float music) noexcept {
    masterVol_ = std::clamp(master, 0.0f, 2.0f);
    engineVol_ = std::clamp(engine, 0.0f, 2.0f);
    sfxVol_ = std::clamp(sfx, 0.0f, 2.0f);
    uiVol_ = std::clamp(ui, 0.0f, 2.0f);
    musicVol_ = std::clamp(music, 0.0f, 2.0f);
    if (engine_) {
        engine_->SetBusVolume(bgl::audio::AudioBus::Master, masterVol_);
        engine_->SetBusVolume(bgl::audio::AudioBus::Engine, engineVol_);
        engine_->SetBusVolume(bgl::audio::AudioBus::Sfx, sfxVol_);
        engine_->SetBusVolume(bgl::audio::AudioBus::Ambience, sfxVol_);
        engine_->SetBusVolume(bgl::audio::AudioBus::Ui, uiVol_);
        engine_->SetBusVolume(bgl::audio::AudioBus::Music, musicVol_);
    }
}

void RacerAudio::SetMusicMuted(bool muted) noexcept {
    musicMuted_ = muted;
    if (engine_) {
        engine_->SetBusMute(bgl::audio::AudioBus::Music, muted);
    }
}

void RacerAudio::Update(const sim::ArcadeCarState& car, const sim::RaceSessionState& session,
                        std::span<const sim::SimEvent> events, float throttleInput, bool paused, bool isRain,
                        bool hasOcean, std::span<const glm::vec3> rivalPositions, float dt, bool inCockpitOrHood,
                        std::span<const glm::vec3> rivalVelocities) {
    if (!ready_ || !engine_ || dt <= 0.0f) {
        return;
    }
    const float safeDt{std::min(dt, 0.05f)};
    if (session.phase == sim::RacePhase::Countdown && session.countdownTimer > 2.4f) {
        finalLapPlayed_ = false;
    }
    if (paused) {
        engine_->SetBusLowPassCutoff(bgl::audio::AudioBus::Engine, 720.0f);
        engine_->SetBusLowPassCutoff(bgl::audio::AudioBus::Sfx, 900.0f);
        engine_->SetVolume("eng_idle", 0.14f);
        engine_->SetVolume("eng_mid", 0.0f);
        engine_->SetVolume("eng_high", 0.0f);
        engine_->SetVolume("tx_whine", 0.0f);
        engine_->SetVolume("screech", 0.0f);
        engine_->SetVolume("scrape", 0.0f);
        engine_->SetVolume("boost_loop", 0.0f);
        engine_->SetVolume("curb", 0.0f);
        engine_->SetVolume("roll_dry", 0.0f);
        engine_->SetVolume("roll_wet", 0.0f);
        engine_->SetVolume("roll_gravel", 0.0f);
        engine_->SetVolume("wind", 0.0f);
        engine_->SetVolume("ocean", 0.0f);
        engine_->SetVolume("rain", 0.0f);
        engine_->SetVolume("slipstream", 0.0f);
        engine_->SetVolume("tunnel", 0.0f);
        engine_->SetVolume("rival_eng_0", 0.0f);
        engine_->SetVolume("rival_eng_1", 0.0f);
        return;
    }

    // Real-time DSP: Tunnel reverb (instead of pitch shift!) & Cockpit/Hood low-pass muffling
    engine_->SetReverbPreset(car.inTunnel ? bgl::audio::AudioReverbPreset::Tunnel
                                          : bgl::audio::AudioReverbPreset::OpenAir);
    const float engCutoff{inCockpitOrHood ? 1450.0f : (throttleInput < 0.08f ? 4200.0f : 18500.0f)};
    const float sfxCutoff{inCockpitOrHood ? 2400.0f : 19500.0f};
    engine_->SetBusLowPassCutoff(bgl::audio::AudioBus::Engine, engCutoff);
    engine_->SetBusLowPassCutoff(bgl::audio::AudioBus::Sfx, sfxCutoff);

    auto dec = [safeDt](float& cd) { cd = std::max(0.0f, cd - safeDt); };
    dec(gearShiftCd_);
    dec(wallImpactCd_);
    dec(boostIgniteCd_);
    dec(exitBoostCd_);
    dec(boostPadCd_);
    dec(wrongWayCd_);

    // 1. Preloaded zero-I/O one-shot triggers + sidechain ducking
    for (const auto& ev : events) {
        switch (ev.type) {
        case sim::SimEventType::CountdownTick:
            PlayOneShot("countdown_beep.wav", "countdown_beep.wav", 0.55f,
                        0.92f + 0.08f * static_cast<float>(4 - ev.intVal), bgl::audio::AudioBus::Ui);
            break;
        case sim::SimEventType::CountdownGo:
            PlayOneShot("countdown_go.wav", "countdown_go.wav", 0.72f, 1.0f, bgl::audio::AudioBus::Ui);
            break;
        case sim::SimEventType::StartBoost:
            PlayOneShot("start_boost.wav", "start_boost.wav", 0.78f);
            engine_->TriggerBusDuck(bgl::audio::AudioBus::Engine, -3.5f, 0.14f, 0.25f);
            break;
        case sim::SimEventType::GearShift:
            if (gearShiftCd_ <= 0.0f) {
                gearShiftCd_ = 0.20f;
                const float gPitch{0.92f + 0.04f * static_cast<float>(ev.intVal)};
                PlayOneShot("gear_shift_clunk.wav", "gear_shift_clunk.wav", 0.36f, gPitch);
                PlayOneShot("exhaust_pop.wav", "exhaust_pop.wav", 0.28f, gPitch + 0.04f);
                engine_->TriggerBusDuck(bgl::audio::AudioBus::Engine, -3.0f, 0.055f, 0.12f);
            }
            break;
        case sim::SimEventType::ThrottleLiftPop:
            PlayOneShot("turbo_flutter.wav", "turbo_flutter.wav", 0.42f, 1.0f);
            PlayOneShot("exhaust_pop.wav", "exhaust_pop.wav", 0.36f, 1.04f);
            break;
        case sim::SimEventType::NearMiss:
            PlayOneShot("near_miss_whoosh.wav", "near_miss_whoosh.wav", 0.62f, 1.0f);
            break;
        case sim::SimEventType::PuddleSplash:
            PlayOneShot("puddle_splash.wav", "puddle_splash.wav", 0.56f, 1.0f);
            break;
        case sim::SimEventType::DestructibleHit:
            PlayOneShot("rubber_debris.wav", "rubber_debris.wav", 0.50f, 1.0f);
            break;
        case sim::SimEventType::OverdriveIgnite:
            PlayOneShot("boost_ignite.wav", "boost_ignite.wav", 0.85f, 1.18f);
            engine_->TriggerBusDuck(bgl::audio::AudioBus::Engine, -4.5f, 0.20f, 0.35f);
            break;
        case sim::SimEventType::BoostIgnite:
            if (boostIgniteCd_ <= 0.0f) {
                boostIgniteCd_ = 0.25f;
                PlayOneShot("boost_ignite.wav", "boost_ignite.wav", 0.75f);
                engine_->TriggerBusDuck(bgl::audio::AudioBus::Engine, -3.5f, 0.16f, 0.28f);
            }
            break;
        case sim::SimEventType::ExitBoost:
            if (exitBoostCd_ <= 0.0f) {
                exitBoostCd_ = 0.20f;
                const char* fn{(ev.intVal >= 3) ? "exit_boost_ultra.wav"
                                                : ((ev.intVal == 2) ? "exit_boost_super.wav" : "exit_boost_mini.wav")};
                PlayOneShot(fn, fn, (ev.intVal >= 3) ? 0.72f : ((ev.intVal == 2) ? 0.64f : 0.56f));
            }
            break;
        case sim::SimEventType::DriftBank:
            if (ev.value0 >= 150.0f) {
                PlayOneShot("drift_bank.wav", "drift_bank.wav", 0.50f, 1.0f, bgl::audio::AudioBus::Ui);
            }
            break;
        case sim::SimEventType::DriftSwitch:
            PlayOneShot("checkpoint_split.wav", "checkpoint_split.wav", 0.48f,
                        1.0f + 0.08f * static_cast<float>(ev.intVal), bgl::audio::AudioBus::Ui);
            break;
        case sim::SimEventType::CloseWallBonus:
        case sim::SimEventType::CurbBonus:
            PlayOneShot("ui_confirm.wav", "ui_confirm.wav", 0.42f, 1.15f, bgl::audio::AudioBus::Ui);
            break;
        case sim::SimEventType::ComboLost:
            PlayOneShot("combo_lost.wav", "combo_lost.wav", 0.60f);
            break;
        case sim::SimEventType::WallHardImpact:
            if (wallImpactCd_ <= 0.0f) {
                wallImpactCd_ = 0.30f;
                PlayOneShot("wall_impact.wav", "wall_impact.wav", 0.75f);
                engine_->TriggerBusDuck(bgl::audio::AudioBus::Engine, -3.5f, 0.08f, 0.22f);
            }
            break;
        case sim::SimEventType::BoostPad:
            if (boostPadCd_ <= 0.0f) {
                boostPadCd_ = 0.45f;
                PlayOneShot("boost_pad.wav", "boost_pad.wav", 0.70f);
            }
            break;
        case sim::SimEventType::CheckpointSplit:
            PlayOneShot("checkpoint_split.wav", "checkpoint_split.wav", 0.54f, (ev.value0 <= 0.0f) ? 1.12f : 0.94f,
                        bgl::audio::AudioBus::Ui);
            break;
        case sim::SimEventType::LapComplete:
            PlayOneShot("lap_complete.wav", "lap_complete.wav", 0.72f, 1.0f, bgl::audio::AudioBus::Ui);
            if (!finalLapPlayed_ && session.currentLap == session.totalLaps && session.totalLaps > 1) {
                finalLapPlayed_ = true;
                PlayOneShot("final_lap_stinger.wav", "final_lap_stinger.wav", 0.62f, 1.0f, bgl::audio::AudioBus::Ui);
            }
            break;
        case sim::SimEventType::RaceFinish:
            PlayOneShot("new_record.wav", "new_record.wav", 0.80f, 1.0f, bgl::audio::AudioBus::Ui);
            break;
        case sim::SimEventType::CarBump:
            if (wallImpactCd_ <= 0.0f) {
                wallImpactCd_ = 0.22f;
                PlayOneShot("car_bump.wav", "car_bump.wav", 0.70f);
            }
            break;
        case sim::SimEventType::AirborneLand:
            PlayOneShot("landing_thud.wav", "landing_thud.wav", 0.78f);
            break;
        default:
            break;
        }
    }

    if (session.wrongWay && wrongWayCd_ <= 0.0f) {
        wrongWayCd_ = 0.80f;
        PlayOneShot("wrong_way_beep.wav", "wrong_way_beep.wav", 0.50f, 1.0f, bgl::audio::AudioBus::Ui);
    }

    // 2. 3-band crossfade engine + transmission whine
    const float ema{1.0f - std::exp(-safeDt / 0.035f)};
    const bool boostOn{car.boostActive || car.boostPadTimer > 0.0f};
    smoothRpm_ = glm::mix(smoothRpm_, std::clamp(car.rpm01, 0.0f, 1.0f), ema);
    const float targetEngVol{0.34f + 0.34f * std::clamp(throttleInput, 0.0f, 1.0f) + (boostOn ? 0.12f : 0.0f)};
    smoothEngVol_ = glm::mix(smoothEngVol_, targetEngVol, ema);

    const float wIdle{1.0f - SmoothStep(0.18f, 0.48f, smoothRpm_)};
    const float wHigh{SmoothStep(0.55f, 0.88f, smoothRpm_)};
    const float wMid{std::max(0.0f, 1.0f - wIdle * 0.85f - wHigh * 0.75f)};
    engine_->SetVolume("eng_idle", wIdle * smoothEngVol_ * 0.85f);
    engine_->SetPitch("eng_idle", 0.82f + 0.62f * smoothRpm_);
    engine_->SetVolume("eng_mid", wMid * smoothEngVol_ * 0.92f);
    engine_->SetPitch("eng_mid", 0.62f + 0.92f * smoothRpm_);
    engine_->SetVolume("eng_high", wHigh * smoothEngVol_ * 1.05f);
    engine_->SetPitch("eng_high", 0.74f + 0.72f * smoothRpm_ + (boostOn ? 0.08f : 0.0f));

    const float spd01{std::clamp(car.speedKmh / 240.0f, 0.0f, 1.0f)};
    engine_->SetVolume("tx_whine", spd01 * (0.04f + 0.09f * std::clamp(throttleInput, 0.0f, 1.0f)));
    engine_->SetPitch("tx_whine", 0.55f + 1.45f * spd01);

    // 3. Surface roll (dry / wet / gravel) & tire/wall SFX
    const bool onGravel{!car.isAirborne && std::abs(car.d) > 6.8f};
    const float rollBase{car.isAirborne ? 0.0f : SmoothStep(15.0f, 140.0f, car.speedKmh)};
    engine_->SetVolume("roll_dry", (onGravel || isRain) ? 0.0f : rollBase * 0.22f);
    engine_->SetPitch("roll_dry", 0.75f + 0.55f * spd01);
    engine_->SetVolume("roll_wet", (!onGravel && isRain) ? rollBase * 0.30f : 0.0f);
    engine_->SetPitch("roll_wet", 0.80f + 0.50f * spd01);
    engine_->SetVolume("roll_gravel", onGravel ? rollBase * 0.38f : 0.0f);
    engine_->SetPitch("roll_gravel", 0.85f + 0.45f * spd01);

    const float absSlip{std::abs(car.slipAngleDeg)};
    const float screechVol{
        (absSlip > 12.0f) ? (SmoothStep(12.0f, 28.0f, absSlip) * std::clamp(car.speedKmh / 140.0f, 0.0f, 1.0f) * 0.55f)
                          : 0.0f};
    engine_->SetVolume("screech", screechVol);
    engine_->SetPitch("screech", 0.92f + 0.20f * std::clamp(absSlip / 40.0f, 0.0f, 1.0f));

    const float scrapeVol{car.inWallSlide ? std::clamp(car.speedKmh / 180.0f, 0.15f, 0.60f) : 0.0f};
    engine_->SetVolume("scrape", scrapeVol);
    engine_->SetPitch("scrape", 0.85f + 0.35f * spd01);
    engine_->SetVolume("boost_loop", boostOn ? 0.48f : 0.0f);

    const float curbVol{(car.onCurb && car.speedKmh > 25.0f) ? std::clamp(car.speedKmh / 160.0f, 0.10f, 0.40f) : 0.0f};
    engine_->SetVolume("curb", curbVol);
    engine_->SetPitch("curb", 0.75f + 0.55f * spd01);

    engine_->SetVolume("wind", (car.speedKmh > 130.0f) ? SmoothStep(130.0f, 290.0f, car.speedKmh) * 0.28f : 0.0f);
    const float coastalFactor{1.0f - SmoothStep(4.0f, 16.0f, car.trackGroundY) * 0.65f};
    engine_->SetVolume("ocean", hasOcean ? (0.14f * coastalFactor) : 0.0f);
    engine_->SetVolume("rain", isRain ? 0.32f : 0.0f);
    engine_->SetVolume("slipstream", car.slipstreamStrength * 0.36f);
    engine_->SetPitch("slipstream", 0.88f + 0.35f * car.slipstreamStrength);
    engine_->SetVolume("tunnel", car.inTunnel ? 0.28f : 0.0f);

    // 4. Continuously tracked 3D Doppler engines for the 2 closest AI rivals
    if (!rivalPositions.empty()) {
        std::vector<std::pair<float, size_t>> order{};
        order.reserve(rivalPositions.size());
        for (size_t i{0}; i < rivalPositions.size(); ++i) {
            order.push_back({glm::distance(car.worldPos, rivalPositions[i]), i});
        }
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t slot{0}; slot < 2; ++slot) {
            const std::string id{std::format("rival_eng_{}", slot)};
            if (slot < order.size() && order[slot].first < 110.0f) {
                const size_t ri{order[slot].second};
                const glm::vec3 vel{(ri < rivalVelocities.size()) ? rivalVelocities[ri] : glm::vec3{0.0f}};
                const float rSpd01{std::clamp(glm::length(vel) / 70.0f, 0.0f, 1.0f)};
                engine_->SetEmitterPosition(id, rivalPositions[ri]);
                engine_->SetEmitterVelocity(id, vel);
                engine_->SetPitch(id, 0.72f + 0.85f * rSpd01);
                engine_->SetVolume(id, 0.34f * (1.0f - SmoothStep(45.0f, 110.0f, order[slot].first)));
            } else {
                engine_->SetVolume(id, 0.0f);
            }
        }
    }
}

void RacerAudio::StopAllLoops() noexcept {
    if (!engine_) {
        return;
    }
    for (const char* id : {"eng_idle", "eng_mid", "eng_high", "tx_whine", "screech", "scrape", "boost_loop", "curb",
                           "roll_dry", "roll_wet", "roll_gravel", "wind", "ocean", "rain", "slipstream", "tunnel",
                           "rival_eng_0", "rival_eng_1"}) {
        engine_->StopSound(id);
    }
    engine_->StopMusic(0.15f);
}

void RacerAudio::Shutdown() {
    StopAllLoops();
    engine_ = nullptr;
    ready_ = false;
}

} // namespace racer::render