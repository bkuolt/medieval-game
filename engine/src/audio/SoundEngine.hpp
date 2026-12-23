/**
 * @file SoundEngine.hpp
 * @brief 3D Spatial Audio Engine using miniaudio with mixing buses, DSP filters, reverb, preload cache,
 *        Doppler velocity, voice instancing, music streaming, and glTF KHR_audio integration.
 */
#ifndef BGL_AUDIO_SOUNDENGINE_HPP
#define BGL_AUDIO_SOUNDENGINE_HPP

#include "core/Types.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <memory>
#if defined(BGL_ENABLE_AUDIO) && !defined(BGL_PLATFORM_WASM)
#include <miniaudio.h>
#endif
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bgl::audio {

enum class AudioBus : uint8_t {
    Master = 0,
    Engine = 1,
    Sfx = 2,
    Ambience = 3,
    Music = 4,
    Ui = 5,
};

enum class AudioReverbPreset : uint8_t {
    OpenAir = 0,
    Tunnel,
    Bridge,
    Canyon,
    Forest,
};

struct AudioSpatialParams {
    float minDistance{3.0f};
    float maxDistance{160.0f};
    float rolloff{1.0f};
    float dopplerFactor{1.0f};
    float innerConeDeg{360.0f};
    float outerConeDeg{360.0f};
    float outerConeGain{1.0f};
};

struct AudioStats {
    uint32_t activeVoices{0};
    uint32_t preloadedSounds{0};
    uint64_t preloadedBytes{0};
    float masterVolume{1.0f};
    float reverbWet{0.0f};
    bool reverbActive{false};
};

/**
 * @class SoundEngine
 * @brief Spatial audio playback, mixing buses, DSP filtering/reverb, and 3D emitter binding for scene nodes.
 */
class SoundEngine {
public:
    static constexpr size_t kBusCount{6u};
    static constexpr uint32_t kMaxVoices{48u};

    SoundEngine();
    ~SoundEngine();

    SoundEngine(const SoundEngine&) = delete;
    SoundEngine& operator=(const SoundEngine&) = delete;

    core::Result<void> Initialize();
    void Shutdown();
    void Update(float dt);
    void UnlockOnUserGesture() noexcept;

    // --- Listener (legacy 2-arg + full Doppler/Up overload) ---
    void UpdateListener(const glm::vec3& position, const glm::vec3& forward);
    void UpdateListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up,
                        const glm::vec3& velocity);

    // --- Preload Cache & Fire-and-Forget One-Shots (zero disk I/O during gameplay) ---
    core::Result<void> PreloadSound(std::string_view soundKey, std::string_view filePath);
    void UnloadSound(std::string_view soundKey);
    core::Result<void> PlayOneShot2D(std::string_view soundKey, std::string_view filePath, float volume = 1.0f,
                                     float pitch = 1.0f, AudioBus bus = AudioBus::Sfx);
    core::Result<void> PlayOneShot3D(std::string_view soundKey, std::string_view filePath, const glm::vec3& position,
                                     const glm::vec3& velocity = glm::vec3{0.0f}, float volume = 1.0f,
                                     float pitch = 1.0f, AudioBus bus = AudioBus::Sfx,
                                     const AudioSpatialParams& spatial = {});

    // --- Named persistent emitters (loops / tracked 3D sources) ---
    core::Result<void> PlaySound3D(std::string_view soundId, std::string_view filePath, const glm::vec3& position,
                                   bool loop = false, AudioBus bus = AudioBus::Sfx);
    core::Result<void> PlaySound2D(std::string_view soundId, std::string_view filePath, bool loop = false,
                                   float volume = 1.0f, float pitch = 1.0f, AudioBus bus = AudioBus::Sfx);

    void SetPitch(std::string_view soundId, float pitch);
    void SetVolume(std::string_view soundId, float volume);
    void FadeVolume(std::string_view soundId, float targetVolume, float durationSec);
    void StopSoundWithFade(std::string_view soundId, float fadeOutSec);
    [[nodiscard]] bool IsPlaying(std::string_view soundId) const;
    void SetEmitterPosition(std::string_view soundId, const glm::vec3& position);
    void SetEmitterVelocity(std::string_view soundId, const glm::vec3& velocity);
    void SetEmitterSpatialParams(std::string_view soundId, const AudioSpatialParams& params);
    void StopSound(std::string_view soundId);

    // --- Mixing Buses & Sidechain Ducking ---
    void SetBusVolume(AudioBus bus, float volume) noexcept;
    [[nodiscard]] float GetBusVolume(AudioBus bus) const noexcept;
    void SetBusMute(AudioBus bus, bool muted) noexcept;
    void FadeBusVolume(AudioBus bus, float targetVolume, float durationSec) noexcept;
    void SetBusLowPassCutoff(AudioBus bus, float cutoffHz) noexcept;
    void SetGlobalTimeScale(float scale) noexcept;
    void TriggerBusDuck(AudioBus targetBus, float reductionDb, float holdSec, float releaseSec) noexcept;

    // --- Environmental Reverb / Delay DSP ---
    void SetReverbPreset(AudioReverbPreset preset) noexcept;
    void SetEnvironmentReverb(float wet01, float delayMs, float decay01) noexcept;

    // --- Streaming Background Music ---
    core::Result<void> CrossfadeMusic(std::string_view filePath, float fadeSec = 1.2f, bool loop = true);
    void StopMusic(float fadeOutSec = 0.8f);

    [[nodiscard]] AudioStats GetStats() const noexcept;
    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }

private:
    struct TransparentStringHash {
        using is_transparent = void;
        [[nodiscard]] size_t operator()(std::string_view sv) const noexcept {
            return std::hash<std::string_view>{}(sv);
        }
    };

    struct BusState {
        float baseVolume{1.0f};
        float fadeTarget{1.0f};
        float fadeSpeed{0.0f};
        float duckGain{1.0f};
        float duckTarget{1.0f};
        float duckHoldSec{0.0f};
        float duckReleaseSec{0.25f};
        float lpfHz{20000.0f};
        bool muted{false};
    };

    struct ActiveVoice {
        std::string id{};
        AudioBus bus{AudioBus::Sfx};
        float basePitch{1.0f};
        float stopFadeTimer{-1.0f};
        bool oneShot{false};
#if defined(BGL_ENABLE_AUDIO) && !defined(BGL_PLATFORM_WASM)
        std::unique_ptr<ma_sound> sound{};
#endif
    };

    core::Result<void> PlaySoundInternal(std::string_view soundId, std::string_view filePath,
                                         const glm::vec3* position3D, bool loop, float volume, float pitch,
                                         AudioBus bus);
    void ApplyBusGain(AudioBus bus) noexcept;
    void ApplyBusLpf(AudioBus bus) noexcept;
    void SweepFinishedVoices() noexcept;

    bool initialized_{false};
    std::array<BusState, kBusCount> buses_{};
    float globalTimeScale_{1.0f};
    float targetReverbWet_{0.0f};
    float currentReverbWet_{0.0f};
    float reverbDelayMs_{85.0f};
    float reverbDecay_{0.35f};
    uint64_t nextOneShotSeq_{1u};

#if defined(BGL_ENABLE_AUDIO) && !defined(BGL_PLATFORM_WASM)
    ma_engine engine_{};
    std::array<ma_sound_group, kBusCount> busGroups_{};
    ma_lpf_node engineLpfNode_{};
    ma_lpf_node sfxLpfNode_{};
    ma_delay_node reverbDelayNode_{};
    bool dspNodesReady_{false};
    bool busGroupsReady_{false};

    std::unordered_map<std::string, std::unique_ptr<ma_sound>, TransparentStringHash, std::equal_to<>> preloadCache_{};
    std::unordered_map<std::string, uint64_t, TransparentStringHash, std::equal_to<>> preloadSizes_{};
    std::unordered_map<std::string, ActiveVoice, TransparentStringHash, std::equal_to<>> activeSounds_{};
    std::vector<ActiveVoice> oneShotVoices_{};
    std::unique_ptr<ma_sound> activeMusic_{};
    std::string activeMusicPath_{};
#endif
};

} // namespace bgl::audio

#endif // BGL_AUDIO_SOUNDENGINE_HPP