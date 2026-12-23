/**
 * @file SoundEngine.cpp
 * @brief Implementation of miniaudio 3D spatial audio engine with buses, DSP LPF/reverb, preload cache,
 *        Doppler velocity, fade helpers, music streaming, and one-shot voice pooling.
 */
#if defined(BGL_ENABLE_AUDIO) && !defined(BGL_PLATFORM_WASM)
#define MINIAUDIO_IMPLEMENTATION
#endif
#include "audio/SoundEngine.hpp"
#include "core/Log.hpp"
#include "core/Vfs.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <system_error>

namespace bgl::audio {

namespace {

[[nodiscard]] bool IsFiniteVec3(const glm::vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

[[nodiscard]] size_t BusIndex(AudioBus bus) noexcept {
    return std::min(static_cast<size_t>(bus), SoundEngine::kBusCount - 1u);
}

} // namespace

SoundEngine::SoundEngine() {
    for (auto& b : buses_) {
        b = BusState{};
    }
}

SoundEngine::~SoundEngine() {
    Shutdown();
}

#if defined(BGL_ENABLE_AUDIO) && !defined(BGL_PLATFORM_WASM)
core::Result<void> SoundEngine::Initialize() {
    if (initialized_) {
        return {};
    }
    ma_engine_config config = ma_engine_config_init();
    ma_result result = ma_engine_init(&config, &engine_);
    if (result != MA_SUCCESS) {
        return std::unexpected("Failed to initialize miniaudio engine");
    }

    // Initialize hierarchical mixing buses: Master -> Engine/Sfx/Ambience/Music/Ui
    busGroupsReady_ = true;
    if (ma_sound_group_init(&engine_, 0, nullptr, &busGroups_[0]) != MA_SUCCESS) {
        busGroupsReady_ = false;
    } else {
        for (size_t i{1}; i < kBusCount; ++i) {
            if (ma_sound_group_init(&engine_, 0, &busGroups_[0], &busGroups_[i]) != MA_SUCCESS) {
                busGroupsReady_ = false;
                break;
            }
        }
    }

    // Insert real-time DSP nodes (LPF on Engine & Sfx, Delay send on Master-parallel reverb)
    if (busGroupsReady_) {
        const ma_uint32 sr{ma_engine_get_sample_rate(&engine_)};
        const ma_uint32 ch{ma_engine_get_channels(&engine_)};
        ma_node_graph* graph{ma_engine_get_node_graph(&engine_)};
        ma_lpf_node_config engLpfCfg{ma_lpf_node_config_init(ch, sr, 20000.0, 2)};
        ma_lpf_node_config sfxLpfCfg{ma_lpf_node_config_init(ch, sr, 20000.0, 2)};
        const ma_uint32 delayFrames{std::max<ma_uint32>(64u, sr / 4u)}; // up to 250 ms slapback
        ma_delay_node_config delayCfg{ma_delay_node_config_init(ch, sr, delayFrames, 0.35f)};
        delayCfg.delay.wet = 0.0f;
        delayCfg.delay.dry = 1.0f;
        if (ma_lpf_node_init(graph, &engLpfCfg, nullptr, &engineLpfNode_) == MA_SUCCESS &&
            ma_lpf_node_init(graph, &sfxLpfCfg, nullptr, &sfxLpfNode_) == MA_SUCCESS &&
            ma_delay_node_init(graph, &delayCfg, nullptr, &reverbDelayNode_) == MA_SUCCESS) {
            ma_node_attach_output_bus(&busGroups_[BusIndex(AudioBus::Engine)], 0, &engineLpfNode_, 0);
            ma_node_attach_output_bus(&engineLpfNode_, 0, &busGroups_[BusIndex(AudioBus::Master)], 0);
            ma_node_attach_output_bus(&busGroups_[BusIndex(AudioBus::Sfx)], 0, &sfxLpfNode_, 0);
            ma_node_attach_output_bus(&sfxLpfNode_, 0, &busGroups_[BusIndex(AudioBus::Master)], 0);
            ma_node_attach_output_bus(&busGroups_[BusIndex(AudioBus::Master)], 0, &reverbDelayNode_, 0);
            ma_node_attach_output_bus(&reverbDelayNode_, 0, ma_node_graph_get_endpoint(graph), 0);
            dspNodesReady_ = true;
        }
    }

    oneShotVoices_.reserve(kMaxVoices);
    initialized_ = true;
    for (size_t i{0}; i < kBusCount; ++i) {
        ApplyBusGain(static_cast<AudioBus>(i));
    }
    BGL_LOG_INFO("3D Spatial SoundEngine initialized (buses={}, dsp={}).", busGroupsReady_, dspNodesReady_);
    return {};
}

void SoundEngine::Shutdown() {
    if (!initialized_) {
        return;
    }
    for (auto& [id, v] : activeSounds_) {
        if (v.sound) {
            ma_sound_stop(v.sound.get());
            ma_sound_uninit(v.sound.get());
        }
    }
    activeSounds_.clear();
    for (auto& v : oneShotVoices_) {
        if (v.sound) {
            ma_sound_stop(v.sound.get());
            ma_sound_uninit(v.sound.get());
        }
    }
    oneShotVoices_.clear();
    if (activeMusic_) {
        ma_sound_stop(activeMusic_.get());
        ma_sound_uninit(activeMusic_.get());
        activeMusic_.reset();
    }
    activeMusicPath_.clear();
    for (auto& [k, s] : preloadCache_) {
        if (s) {
            ma_sound_uninit(s.get());
        }
    }
    preloadCache_.clear();
    preloadSizes_.clear();

    if (dspNodesReady_) {
        ma_delay_node_uninit(&reverbDelayNode_, nullptr);
        ma_lpf_node_uninit(&sfxLpfNode_, nullptr);
        ma_lpf_node_uninit(&engineLpfNode_, nullptr);
        dspNodesReady_ = false;
    }
    if (busGroupsReady_) {
        for (size_t i{kBusCount}; i > 0; --i) {
            ma_sound_group_uninit(&busGroups_[i - 1u]);
        }
        busGroupsReady_ = false;
    }
    ma_engine_uninit(&engine_);
    initialized_ = false;
    BGL_LOG_INFO("3D Spatial SoundEngine shutdown completed.");
}

void SoundEngine::UnlockOnUserGesture() noexcept {}

void SoundEngine::SweepFinishedVoices() noexcept {
    for (auto it = oneShotVoices_.begin(); it != oneShotVoices_.end();) {
        if (!it->sound || (!ma_sound_is_playing(it->sound.get()) && ma_sound_at_end(it->sound.get()) == MA_TRUE) ||
            (it->stopFadeTimer == 0.0f)) {
            if (it->sound) {
                ma_sound_stop(it->sound.get());
                ma_sound_uninit(it->sound.get());
            }
            it = oneShotVoices_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = activeSounds_.begin(); it != activeSounds_.end();) {
        if (it->second.stopFadeTimer == 0.0f) {
            if (it->second.sound) {
                ma_sound_stop(it->second.sound.get());
                ma_sound_uninit(it->second.sound.get());
            }
            it = activeSounds_.erase(it);
        } else {
            ++it;
        }
    }
}

void SoundEngine::Update(float dt) {
    if (!initialized_ || !std::isfinite(dt) || dt <= 0.0f) {
        return;
    }
    const float safeDt{std::min(dt, 0.1f)};

    // Smooth bus fades and sidechain ducking envelopes
    for (size_t i{0}; i < kBusCount; ++i) {
        auto& b{buses_[i]};
        bool dirty{false};
        if (b.fadeSpeed > 0.0f && std::abs(b.baseVolume - b.fadeTarget) > 1e-4f) {
            const float step{b.fadeSpeed * safeDt};
            if (std::abs(b.fadeTarget - b.baseVolume) <= step) {
                b.baseVolume = b.fadeTarget;
                b.fadeSpeed = 0.0f;
            } else {
                b.baseVolume += (b.fadeTarget > b.baseVolume ? step : -step);
            }
            dirty = true;
        }
        if (b.duckHoldSec > 0.0f) {
            b.duckHoldSec = std::max(0.0f, b.duckHoldSec - safeDt);
            const float atk{1.0f - std::exp(-safeDt / 0.025f)};
            b.duckGain += (b.duckTarget - b.duckGain) * atk;
            dirty = true;
        } else if (std::abs(b.duckGain - 1.0f) > 1e-3f) {
            const float rel{1.0f - std::exp(-safeDt / std::max(0.04f, b.duckReleaseSec))};
            b.duckGain += (1.0f - b.duckGain) * rel;
            if (std::abs(b.duckGain - 1.0f) <= 1e-3f) {
                b.duckGain = 1.0f;
            }
            dirty = true;
        }
        if (dirty) {
            ApplyBusGain(static_cast<AudioBus>(i));
        }
    }

    // Smooth fade-out timers
    auto tickFade = [safeDt](ActiveVoice& v) {
        if (v.stopFadeTimer > 0.0f) {
            v.stopFadeTimer = std::max(0.0f, v.stopFadeTimer - safeDt);
        }
    };
    for (auto& [id, v] : activeSounds_) {
        tickFade(v);
    }
    for (auto& v : oneShotVoices_) {
        tickFade(v);
    }

    // Smooth environmental reverb wet mix
    if (dspNodesReady_ && std::abs(currentReverbWet_ - targetReverbWet_) > 1e-3f) {
        currentReverbWet_ += (targetReverbWet_ - currentReverbWet_) * (1.0f - std::exp(-safeDt * 4.5f));
        ma_delay_node_set_wet(&reverbDelayNode_, std::clamp(currentReverbWet_, 0.0f, 0.75f));
        ma_delay_node_set_decay(&reverbDelayNode_, std::clamp(reverbDecay_, 0.05f, 0.72f));
    }

    SweepFinishedVoices();
}

void SoundEngine::UpdateListener(const glm::vec3& position, const glm::vec3& forward) {
    UpdateListener(position, forward, glm::vec3{0.0f, 1.0f, 0.0f}, glm::vec3{0.0f});
}

void SoundEngine::UpdateListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up,
                                 const glm::vec3& velocity) {
    if (!initialized_) {
        return;
    }
    const glm::vec3 safePos = IsFiniteVec3(position) ? position : glm::vec3{0.0f};
    const float fwdLenSq = glm::dot(forward, forward);
    const glm::vec3 safeFwd =
        (IsFiniteVec3(forward) && fwdLenSq > 1e-10f) ? (forward / std::sqrt(fwdLenSq)) : glm::vec3{0.0f, 0.0f, -1.0f};
    const float upLenSq = glm::dot(up, up);
    const glm::vec3 safeUp =
        (IsFiniteVec3(up) && upLenSq > 1e-10f) ? (up / std::sqrt(upLenSq)) : glm::vec3{0.0f, 1.0f, 0.0f};
    const glm::vec3 safeVel = IsFiniteVec3(velocity) ? glm::clamp(velocity, glm::vec3{-200.0f}, glm::vec3{200.0f})
                                                     : glm::vec3{0.0f};
    ma_engine_listener_set_position(&engine_, 0, safePos.x, safePos.y, safePos.z);
    ma_engine_listener_set_direction(&engine_, 0, safeFwd.x, safeFwd.y, safeFwd.z);
    ma_engine_listener_set_world_up(&engine_, 0, safeUp.x, safeUp.y, safeUp.z);
    ma_engine_listener_set_velocity(&engine_, 0, safeVel.x, safeVel.y, safeVel.z);
}

core::Result<void> SoundEngine::PreloadSound(std::string_view soundKey, std::string_view filePath) {
    if (!initialized_) {
        return std::unexpected("SoundEngine not initialized");
    }
    const std::string key{soundKey};
    const auto resolvedOpt{core::Vfs::Instance().Resolve(filePath)};
    const std::string path{resolvedOpt ? resolvedOpt->string() : std::string{filePath}};
    if (preloadCache_.find(key) != preloadCache_.end()) {
        return {};
    }
    std::error_code ec;
    if (path.empty() || !std::filesystem::is_regular_file(path, ec) || ec) {
        return std::unexpected("Failed to preload sound file: " + path);
    }
    auto sound = std::make_unique<ma_sound>();
    const ma_result res{
        ma_sound_init_from_file(&engine_, path.c_str(), MA_SOUND_FLAG_DECODE, nullptr, nullptr, sound.get())};
    if (res != MA_SUCCESS) {
        return std::unexpected("Failed to decode sound file: " + path);
    }
    const uint64_t bytes{static_cast<uint64_t>(std::filesystem::file_size(path, ec))};
    preloadCache_[key] = std::move(sound);
    preloadSizes_[key] = ec ? 0u : bytes;
    return {};
}

void SoundEngine::UnloadSound(std::string_view soundKey) {
    const std::string key{soundKey};
    if (auto it = preloadCache_.find(key); it != preloadCache_.end()) {
        if (it->second) {
            ma_sound_uninit(it->second.get());
        }
        preloadCache_.erase(it);
    }
    preloadSizes_.erase(key);
}

core::Result<void> SoundEngine::PlayOneShot2D(std::string_view soundKey, std::string_view filePath, float volume,
                                              float pitch, AudioBus bus) {
    if (!initialized_) {
        return std::unexpected("SoundEngine not initialized");
    }
    SweepFinishedVoices();
    if (oneShotVoices_.size() + activeSounds_.size() >= kMaxVoices && !oneShotVoices_.empty()) {
        // Steal oldest one-shot voice
        if (oneShotVoices_.front().sound) {
            ma_sound_stop(oneShotVoices_.front().sound.get());
            ma_sound_uninit(oneShotVoices_.front().sound.get());
        }
        oneShotVoices_.erase(oneShotVoices_.begin());
    }

    ma_sound_group* grp{busGroupsReady_ ? &busGroups_[BusIndex(bus)] : nullptr};
    auto sound = std::make_unique<ma_sound>();
    if (preloadCache_.find(soundKey) == preloadCache_.end()) {
        (void)PreloadSound(soundKey, filePath);
    }
    ma_result res{MA_ERROR};
    if (auto it = preloadCache_.find(soundKey); it != preloadCache_.end() && it->second) {
        res = ma_sound_init_copy(&engine_, it->second.get(), MA_SOUND_FLAG_NO_SPATIALIZATION, grp, sound.get());
    }
    if (res != MA_SUCCESS) {
        const std::string id{std::format("__os_{}", nextOneShotSeq_++)};
        return PlaySoundInternal(id, filePath, nullptr, false, volume, pitch, bus);
    }
    const float safeVol{std::isfinite(volume) ? std::clamp(volume, 0.0f, 4.0f) : 1.0f};
    const float safePitch{std::isfinite(pitch) ? std::clamp(pitch, 0.1f, 4.0f) : 1.0f};
    ma_sound_set_spatialization_enabled(sound.get(), MA_FALSE);
    ma_sound_set_volume(sound.get(), safeVol);
    ma_sound_set_pitch(sound.get(), safePitch * ((bus == AudioBus::Ui || bus == AudioBus::Music) ? 1.0f : globalTimeScale_));
    ma_sound_set_looping(sound.get(), MA_FALSE);
    if (ma_sound_start(sound.get()) != MA_SUCCESS) {
        ma_sound_uninit(sound.get());
        return std::unexpected("Failed to start one-shot sound");
    }
    oneShotVoices_.push_back(ActiveVoice{
        .id = std::format("__os_{}", nextOneShotSeq_++),
        .bus = bus,
        .basePitch = safePitch,
        .oneShot = true,
        .sound = std::move(sound),
    });
    return {};
}

core::Result<void> SoundEngine::PlayOneShot3D(std::string_view soundKey, std::string_view filePath,
                                              const glm::vec3& position, const glm::vec3& velocity, float volume,
                                              float pitch, AudioBus bus, const AudioSpatialParams& spatial) {
    if (!initialized_) {
        return std::unexpected("SoundEngine not initialized");
    }
    SweepFinishedVoices();
    if (oneShotVoices_.size() + activeSounds_.size() >= kMaxVoices && !oneShotVoices_.empty()) {
        if (oneShotVoices_.front().sound) {
            ma_sound_stop(oneShotVoices_.front().sound.get());
            ma_sound_uninit(oneShotVoices_.front().sound.get());
        }
        oneShotVoices_.erase(oneShotVoices_.begin());
    }
    ma_sound_group* grp{busGroupsReady_ ? &busGroups_[BusIndex(bus)] : nullptr};
    auto sound = std::make_unique<ma_sound>();
    if (preloadCache_.find(soundKey) == preloadCache_.end()) {
        (void)PreloadSound(soundKey, filePath);
    }
    ma_result res{MA_ERROR};
    if (auto it = preloadCache_.find(soundKey); it != preloadCache_.end() && it->second) {
        res = ma_sound_init_copy(&engine_, it->second.get(), 0, grp, sound.get());
    }
    if (res != MA_SUCCESS) {
        const std::string id{std::format("__os3_{}", nextOneShotSeq_++)};
        return PlaySoundInternal(id, filePath, &position, false, volume, pitch, bus);
    }
    const glm::vec3 safePos = IsFiniteVec3(position) ? position : glm::vec3{0.0f};
    const glm::vec3 safeVel = IsFiniteVec3(velocity) ? glm::clamp(velocity, glm::vec3{-200.0f}, glm::vec3{200.0f})
                                                     : glm::vec3{0.0f};
    const float safeVol{std::isfinite(volume) ? std::clamp(volume, 0.0f, 4.0f) : 1.0f};
    const float safePitch{std::isfinite(pitch) ? std::clamp(pitch, 0.1f, 4.0f) : 1.0f};
    ma_sound_set_spatialization_enabled(sound.get(), MA_TRUE);
    ma_sound_set_position(sound.get(), safePos.x, safePos.y, safePos.z);
    ma_sound_set_velocity(sound.get(), safeVel.x, safeVel.y, safeVel.z);
    ma_sound_set_min_distance(sound.get(), std::max(0.1f, spatial.minDistance));
    ma_sound_set_max_distance(sound.get(), std::max(spatial.minDistance + 0.5f, spatial.maxDistance));
    ma_sound_set_rolloff(sound.get(), std::clamp(spatial.rolloff, 0.0f, 8.0f));
    ma_sound_set_doppler_factor(sound.get(), std::clamp(spatial.dopplerFactor, 0.0f, 4.0f));
    ma_sound_set_cone(sound.get(), glm::radians(spatial.innerConeDeg), glm::radians(spatial.outerConeDeg),
                      std::clamp(spatial.outerConeGain, 0.0f, 1.0f));
    ma_sound_set_volume(sound.get(), safeVol);
    ma_sound_set_pitch(sound.get(), safePitch * globalTimeScale_);
    ma_sound_set_looping(sound.get(), MA_FALSE);
    if (ma_sound_start(sound.get()) != MA_SUCCESS) {
        ma_sound_uninit(sound.get());
        return std::unexpected("Failed to start 3D one-shot sound");
    }
    oneShotVoices_.push_back(ActiveVoice{
        .id = std::format("__os3_{}", nextOneShotSeq_++),
        .bus = bus,
        .basePitch = safePitch,
        .oneShot = true,
        .sound = std::move(sound),
    });
    return {};
}

core::Result<void> SoundEngine::PlaySoundInternal(std::string_view soundId, std::string_view filePath,
                                                  const glm::vec3* position3D, bool loop, float volume, float pitch,
                                                  AudioBus bus) {
    if (!initialized_) {
        return std::unexpected("SoundEngine not initialized");
    }
    const std::string id{soundId};
    const auto resolvedOpt{core::Vfs::Instance().Resolve(filePath)};
    const std::string path{resolvedOpt ? resolvedOpt->string() : std::string{filePath}};

    std::error_code ec;
    if (path.empty() || !std::filesystem::is_regular_file(path, ec) || ec) {
        return std::unexpected("Failed to load sound file: " + path);
    }

    SweepFinishedVoices();
    if (auto existingIt = activeSounds_.find(soundId); existingIt != activeSounds_.end()) {
        if (existingIt->second.sound) {
            ma_sound_stop(existingIt->second.sound.get());
            ma_sound_uninit(existingIt->second.sound.get());
        }
        activeSounds_.erase(existingIt);
    }

    ma_sound_group* grp{busGroupsReady_ ? &busGroups_[BusIndex(bus)] : nullptr};
    auto sound = std::make_unique<ma_sound>();
    const ma_uint32 flags{position3D != nullptr ? 0u : static_cast<ma_uint32>(MA_SOUND_FLAG_NO_SPATIALIZATION)};
    ma_result res{ma_sound_init_from_file(&engine_, path.c_str(), flags, grp, nullptr, sound.get())};
    if (res != MA_SUCCESS) {
        return std::unexpected("Failed to load sound file: " + std::string{filePath});
    }

    if (position3D != nullptr) {
        const auto& p{*position3D};
        const glm::vec3 safePos = IsFiniteVec3(p) ? p : glm::vec3{0.0f};
        ma_sound_set_spatialization_enabled(sound.get(), MA_TRUE);
        ma_sound_set_position(sound.get(), safePos.x, safePos.y, safePos.z);
    } else {
        ma_sound_set_spatialization_enabled(sound.get(), MA_FALSE);
    }
    const float safeVol{std::isfinite(volume) ? std::clamp(volume, 0.0f, 4.0f) : 1.0f};
    const float safePitch{std::isfinite(pitch) ? std::clamp(pitch, 0.1f, 4.0f) : 1.0f};
    ma_sound_set_volume(sound.get(), safeVol);
    ma_sound_set_pitch(sound.get(), safePitch * ((bus == AudioBus::Ui || bus == AudioBus::Music) ? 1.0f : globalTimeScale_));
    ma_sound_set_looping(sound.get(), loop ? MA_TRUE : MA_FALSE);
    if (ma_sound_start(sound.get()) != MA_SUCCESS) {
        ma_sound_uninit(sound.get());
        return std::unexpected("Failed to start sound playback: " + std::string{filePath});
    }

    activeSounds_[id] = ActiveVoice{
        .id = id,
        .bus = bus,
        .basePitch = safePitch,
        .oneShot = false,
        .sound = std::move(sound),
    };
    return {};
}

core::Result<void> SoundEngine::PlaySound3D(std::string_view soundId, std::string_view filePath,
                                            const glm::vec3& position, bool loop, AudioBus bus) {
    return PlaySoundInternal(soundId, filePath, &position, loop, 1.0f, 1.0f, bus);
}

core::Result<void> SoundEngine::PlaySound2D(std::string_view soundId, std::string_view filePath, bool loop,
                                            float volume, float pitch, AudioBus bus) {
    return PlaySoundInternal(soundId, filePath, nullptr, loop, volume, pitch, bus);
}

void SoundEngine::SetPitch(std::string_view soundId, float pitch) {
    if (!initialized_ || !std::isfinite(pitch)) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        const float safePitch{std::clamp(pitch, 0.1f, 4.0f)};
        it->second.basePitch = safePitch;
        const float ts{(it->second.bus == AudioBus::Ui || it->second.bus == AudioBus::Music) ? 1.0f : globalTimeScale_};
        ma_sound_set_pitch(it->second.sound.get(), safePitch * ts);
    }
}

void SoundEngine::SetVolume(std::string_view soundId, float volume) {
    if (!initialized_ || !std::isfinite(volume)) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        ma_sound_set_volume(it->second.sound.get(), std::clamp(volume, 0.0f, 4.0f));
    }
}

void SoundEngine::FadeVolume(std::string_view soundId, float targetVolume, float durationSec) {
    if (!initialized_ || !std::isfinite(targetVolume)) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        const ma_uint64 ms{static_cast<ma_uint64>(std::max(1.0f, durationSec * 1000.0f))};
        ma_sound_set_fade_in_milliseconds(it->second.sound.get(), -1.0f, std::clamp(targetVolume, 0.0f, 4.0f), ms);
    }
}

void SoundEngine::StopSoundWithFade(std::string_view soundId, float fadeOutSec) {
    if (!initialized_) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        const float safeSec{std::max(0.01f, fadeOutSec)};
        ma_sound_set_fade_in_milliseconds(it->second.sound.get(), -1.0f, 0.0f,
                                          static_cast<ma_uint64>(safeSec * 1000.0f));
        it->second.stopFadeTimer = safeSec;
    }
}

bool SoundEngine::IsPlaying(std::string_view soundId) const {
    if (!initialized_) {
        return false;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        return ma_sound_is_playing(it->second.sound.get()) == MA_TRUE;
    }
    return false;
}

void SoundEngine::SetEmitterPosition(std::string_view soundId, const glm::vec3& position) {
    if (!initialized_ || !IsFiniteVec3(position)) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        ma_sound_set_position(it->second.sound.get(), position.x, position.y, position.z);
    }
}

void SoundEngine::SetEmitterVelocity(std::string_view soundId, const glm::vec3& velocity) {
    if (!initialized_ || !IsFiniteVec3(velocity)) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        const glm::vec3 safeVel{glm::clamp(velocity, glm::vec3{-200.0f}, glm::vec3{200.0f})};
        ma_sound_set_velocity(it->second.sound.get(), safeVel.x, safeVel.y, safeVel.z);
    }
}

void SoundEngine::SetEmitterSpatialParams(std::string_view soundId, const AudioSpatialParams& params) {
    if (!initialized_) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end() && it->second.sound) {
        ma_sound_set_min_distance(it->second.sound.get(), std::max(0.1f, params.minDistance));
        ma_sound_set_max_distance(it->second.sound.get(), std::max(params.minDistance + 0.5f, params.maxDistance));
        ma_sound_set_rolloff(it->second.sound.get(), std::clamp(params.rolloff, 0.0f, 8.0f));
        ma_sound_set_doppler_factor(it->second.sound.get(), std::clamp(params.dopplerFactor, 0.0f, 4.0f));
        ma_sound_set_cone(it->second.sound.get(), glm::radians(params.innerConeDeg), glm::radians(params.outerConeDeg),
                          std::clamp(params.outerConeGain, 0.0f, 1.0f));
    }
}

void SoundEngine::StopSound(std::string_view soundId) {
    if (!initialized_) {
        return;
    }
    auto it = activeSounds_.find(soundId);
    if (it != activeSounds_.end()) {
        if (it->second.sound) {
            ma_sound_stop(it->second.sound.get());
            ma_sound_uninit(it->second.sound.get());
        }
        activeSounds_.erase(it);
    }
}

void SoundEngine::ApplyBusGain(AudioBus bus) noexcept {
    if (!initialized_ || !busGroupsReady_) {
        return;
    }
    const auto& b{buses_[BusIndex(bus)]};
    const float gain{b.muted ? 0.0f : std::clamp(b.baseVolume * b.duckGain, 0.0f, 4.0f)};
    ma_sound_group_set_volume(&busGroups_[BusIndex(bus)], gain);
}

void SoundEngine::ApplyBusLpf(AudioBus bus) noexcept {
    if (!initialized_ || !dspNodesReady_) {
        return;
    }
    const float hz{std::clamp(buses_[BusIndex(bus)].lpfHz, 180.0f, 20000.0f)};
    const ma_uint32 sr{ma_engine_get_sample_rate(&engine_)};
    const ma_uint32 ch{ma_engine_get_channels(&engine_)};
    if (bus == AudioBus::Engine) {
        ma_lpf_config cfg{ma_lpf_config_init(ma_format_f32, ch, sr, hz, 2)};
        ma_lpf_node_reinit(&cfg, &engineLpfNode_);
    } else if (bus == AudioBus::Sfx) {
        ma_lpf_config cfg{ma_lpf_config_init(ma_format_f32, ch, sr, hz, 2)};
        ma_lpf_node_reinit(&cfg, &sfxLpfNode_);
    }
}

void SoundEngine::SetBusVolume(AudioBus bus, float volume) noexcept {
    if (!std::isfinite(volume)) {
        return;
    }
    auto& b{buses_[BusIndex(bus)]};
    b.baseVolume = std::clamp(volume, 0.0f, 2.0f);
    b.fadeTarget = b.baseVolume;
    b.fadeSpeed = 0.0f;
    ApplyBusGain(bus);
}

float SoundEngine::GetBusVolume(AudioBus bus) const noexcept {
    return buses_[BusIndex(bus)].baseVolume;
}

void SoundEngine::SetBusMute(AudioBus bus, bool muted) noexcept {
    buses_[BusIndex(bus)].muted = muted;
    ApplyBusGain(bus);
}

void SoundEngine::FadeBusVolume(AudioBus bus, float targetVolume, float durationSec) noexcept {
    if (!std::isfinite(targetVolume)) {
        return;
    }
    auto& b{buses_[BusIndex(bus)]};
    b.fadeTarget = std::clamp(targetVolume, 0.0f, 2.0f);
    const float dur{std::max(0.01f, durationSec)};
    b.fadeSpeed = std::abs(b.fadeTarget - b.baseVolume) / dur;
}

void SoundEngine::SetBusLowPassCutoff(AudioBus bus, float cutoffHz) noexcept {
    if (!std::isfinite(cutoffHz)) {
        return;
    }
    const float clamped{std::clamp(cutoffHz, 180.0f, 20000.0f)};
    auto& b{buses_[BusIndex(bus)]};
    if (std::abs(b.lpfHz - clamped) < 40.0f) {
        return;
    }
    b.lpfHz = clamped;
    ApplyBusLpf(bus);
}

void SoundEngine::SetGlobalTimeScale(float scale) noexcept {
    if (!std::isfinite(scale)) {
        return;
    }
    globalTimeScale_ = std::clamp(scale, 0.25f, 2.0f);
    if (!initialized_) {
        return;
    }
    for (auto& [id, v] : activeSounds_) {
        if (v.sound && v.bus != AudioBus::Ui && v.bus != AudioBus::Music) {
            ma_sound_set_pitch(v.sound.get(), v.basePitch * globalTimeScale_);
        }
    }
}

void SoundEngine::TriggerBusDuck(AudioBus targetBus, float reductionDb, float holdSec, float releaseSec) noexcept {
    auto& b{buses_[BusIndex(targetBus)]};
    const float clampedDb{std::clamp(reductionDb, -36.0f, 0.0f)};
    b.duckTarget = std::pow(10.0f, clampedDb / 20.0f);
    b.duckHoldSec = std::max(b.duckHoldSec, std::max(0.02f, holdSec));
    b.duckReleaseSec = std::max(0.04f, releaseSec);
}

void SoundEngine::SetReverbPreset(AudioReverbPreset preset) noexcept {
    switch (preset) {
    case AudioReverbPreset::OpenAir:
        SetEnvironmentReverb(0.0f, 40.0f, 0.15f);
        break;
    case AudioReverbPreset::Tunnel:
        SetEnvironmentReverb(0.42f, 95.0f, 0.56f);
        break;
    case AudioReverbPreset::Bridge:
        SetEnvironmentReverb(0.24f, 65.0f, 0.36f);
        break;
    case AudioReverbPreset::Canyon:
        SetEnvironmentReverb(0.28f, 145.0f, 0.42f);
        break;
    case AudioReverbPreset::Forest:
        SetEnvironmentReverb(0.10f, 55.0f, 0.22f);
        break;
    }
}

void SoundEngine::SetEnvironmentReverb(float wet01, float delayMs, float decay01) noexcept {
    targetReverbWet_ = std::isfinite(wet01) ? std::clamp(wet01, 0.0f, 0.75f) : 0.0f;
    reverbDelayMs_ = std::isfinite(delayMs) ? std::clamp(delayMs, 20.0f, 240.0f) : 85.0f;
    reverbDecay_ = std::isfinite(decay01) ? std::clamp(decay01, 0.05f, 0.72f) : 0.35f;
}

core::Result<void> SoundEngine::CrossfadeMusic(std::string_view filePath, float fadeSec, bool loop) {
    if (!initialized_) {
        return std::unexpected("SoundEngine not initialized");
    }
    const auto resolvedOpt{core::Vfs::Instance().Resolve(filePath)};
    const std::string path{resolvedOpt ? resolvedOpt->string() : std::string{filePath}};
    if (activeMusic_ && activeMusicPath_ == path) {
        return {};
    }
    StopMusic(fadeSec * 0.5f);
    std::error_code ec;
    if (path.empty() || !std::filesystem::is_regular_file(path, ec) || ec) {
        return std::unexpected("Music file not found: " + path);
    }
    ma_sound_group* grp{busGroupsReady_ ? &busGroups_[BusIndex(AudioBus::Music)] : nullptr};
    auto m = std::make_unique<ma_sound>();
    if (ma_sound_init_from_file(&engine_, path.c_str(), MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION, grp,
                                nullptr, m.get()) != MA_SUCCESS) {
        return std::unexpected("Failed to stream music: " + path);
    }
    ma_sound_set_looping(m.get(), loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_fade_in_milliseconds(m.get(), 0.0f, 1.0f, static_cast<ma_uint64>(std::max(10.0f, fadeSec * 1000.0f)));
    if (ma_sound_start(m.get()) != MA_SUCCESS) {
        ma_sound_uninit(m.get());
        return std::unexpected("Failed to start music playback");
    }
    activeMusic_ = std::move(m);
    activeMusicPath_ = path;
    return {};
}

void SoundEngine::StopMusic(float fadeOutSec) {
    (void)fadeOutSec;
    if (activeMusic_) {
        ma_sound_stop(activeMusic_.get());
        ma_sound_uninit(activeMusic_.get());
        activeMusic_.reset();
    }
    activeMusicPath_.clear();
}

AudioStats SoundEngine::GetStats() const noexcept {
    uint64_t bytes{0};
    for (const auto& [k, sz] : preloadSizes_) {
        bytes += sz;
    }
    return AudioStats{
        .activeVoices = static_cast<uint32_t>(activeSounds_.size() + oneShotVoices_.size() + (activeMusic_ ? 1u : 0u)),
        .preloadedSounds = static_cast<uint32_t>(preloadCache_.size()),
        .preloadedBytes = bytes,
        .masterVolume = buses_[0].baseVolume,
        .reverbWet = currentReverbWet_,
        .reverbActive = (dspNodesReady_ && currentReverbWet_ > 0.01f),
    };
}
#else
core::Result<void> SoundEngine::Initialize() {
    return std::unexpected("Audio backend is disabled in this build");
}
void SoundEngine::Shutdown() {}
void SoundEngine::Update(float) {}
void SoundEngine::UnlockOnUserGesture() noexcept {}
void SoundEngine::UpdateListener(const glm::vec3&, const glm::vec3&) {}
void SoundEngine::UpdateListener(const glm::vec3&, const glm::vec3&, const glm::vec3&, const glm::vec3&) {}
core::Result<void> SoundEngine::PreloadSound(std::string_view, std::string_view) {
    return std::unexpected("Audio backend is disabled in this build");
}
void SoundEngine::UnloadSound(std::string_view) {}
core::Result<void> SoundEngine::PlayOneShot2D(std::string_view, std::string_view, float, float, AudioBus) {
    return std::unexpected("Audio backend is disabled in this build");
}
core::Result<void> SoundEngine::PlayOneShot3D(std::string_view, std::string_view, const glm::vec3&, const glm::vec3&,
                                              float, float, AudioBus, const AudioSpatialParams&) {
    return std::unexpected("Audio backend is disabled in this build");
}
core::Result<void> SoundEngine::PlaySoundInternal(std::string_view, std::string_view, const glm::vec3*, bool, float,
                                                  float, AudioBus) {
    return std::unexpected("Audio backend is disabled in this build");
}
core::Result<void> SoundEngine::PlaySound3D(std::string_view, std::string_view, const glm::vec3&, bool, AudioBus) {
    return std::unexpected("Audio backend is disabled in this build");
}
core::Result<void> SoundEngine::PlaySound2D(std::string_view, std::string_view, bool, float, float, AudioBus) {
    return std::unexpected("Audio backend is disabled in this build");
}
void SoundEngine::SetPitch(std::string_view, float) {}
void SoundEngine::SetVolume(std::string_view, float) {}
void SoundEngine::FadeVolume(std::string_view, float, float) {}
void SoundEngine::StopSoundWithFade(std::string_view, float) {}
bool SoundEngine::IsPlaying(std::string_view) const {
    return false;
}
void SoundEngine::SetEmitterPosition(std::string_view, const glm::vec3&) {}
void SoundEngine::SetEmitterVelocity(std::string_view, const glm::vec3&) {}
void SoundEngine::SetEmitterSpatialParams(std::string_view, const AudioSpatialParams&) {}
void SoundEngine::StopSound(std::string_view) {}
void SoundEngine::ApplyBusGain(AudioBus) noexcept {}
void SoundEngine::ApplyBusLpf(AudioBus) noexcept {}
void SoundEngine::SetBusVolume(AudioBus bus, float v) noexcept {
    if (std::isfinite(v))
        buses_[BusIndex(bus)].baseVolume = std::clamp(v, 0.0f, 2.0f);
}
float SoundEngine::GetBusVolume(AudioBus bus) const noexcept {
    return buses_[BusIndex(bus)].baseVolume;
}
void SoundEngine::SetBusMute(AudioBus bus, bool m) noexcept {
    buses_[BusIndex(bus)].muted = m;
}
void SoundEngine::FadeBusVolume(AudioBus bus, float t, float) noexcept {
    if (std::isfinite(t))
        buses_[BusIndex(bus)].fadeTarget = std::clamp(t, 0.0f, 2.0f);
}
void SoundEngine::SetBusLowPassCutoff(AudioBus bus, float hz) noexcept {
    if (std::isfinite(hz))
        buses_[BusIndex(bus)].lpfHz = std::clamp(hz, 180.0f, 20000.0f);
}
void SoundEngine::SetGlobalTimeScale(float s) noexcept {
    if (std::isfinite(s))
        globalTimeScale_ = std::clamp(s, 0.25f, 2.0f);
}
void SoundEngine::TriggerBusDuck(AudioBus bus, float reductionDb, float holdSec, float releaseSec) noexcept {
    auto& b{buses_[BusIndex(bus)]};
    b.duckTarget = std::pow(10.0f, std::clamp(reductionDb, -36.0f, 0.0f) / 20.0f);
    b.duckHoldSec = std::max(b.duckHoldSec, std::max(0.02f, holdSec));
    b.duckReleaseSec = std::max(0.04f, releaseSec);
}
void SoundEngine::SetReverbPreset(AudioReverbPreset) noexcept {}
void SoundEngine::SetEnvironmentReverb(float wet, float, float) noexcept {
    if (std::isfinite(wet))
        targetReverbWet_ = std::clamp(wet, 0.0f, 0.75f);
}
core::Result<void> SoundEngine::CrossfadeMusic(std::string_view, float, bool) {
    return std::unexpected("Audio backend is disabled in this build");
}
void SoundEngine::StopMusic(float) {}
AudioStats SoundEngine::GetStats() const noexcept {
    return {};
}
#endif

} // namespace bgl::audio