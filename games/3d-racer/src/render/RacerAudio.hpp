/**
 * @file RacerAudio.hpp
 * @brief Dynamic multi-layer racing audio engine (3-band crossfade engine, transmission whine, surface roll,
 *        DSP tunnel reverb, cockpit LPF, sidechain ducking, Doppler 3D rival engines, preloaded one-shots, music).
 */
#ifndef RACER_RENDER_RACERAUDIO_HPP
#define RACER_RENDER_RACERAUDIO_HPP

#include "audio/SoundEngine.hpp"
#include "core/Types.hpp"
#include "sim/RacerTypes.hpp"
#include <span>
#include <string>
#include <string_view>

namespace racer::render {

class RacerAudio {
public:
    bgl::core::Result<void> Initialize(bgl::audio::SoundEngine& engine, std::string_view audioDir);

    void Update(const sim::ArcadeCarState& car, const sim::RaceSessionState& session,
                std::span<const sim::SimEvent> events, float throttleInput, bool paused, bool isRain, bool hasOcean,
                std::span<const glm::vec3> rivalPositions, float dt, bool inCockpitOrHood = false,
                std::span<const glm::vec3> rivalVelocities = {});

    void SetVolumes(float master, float engine, float sfx, float ui, float music = 0.25f) noexcept;
    void SetMusicMuted(bool muted) noexcept;
    [[nodiscard]] bool IsMusicMuted() const noexcept { return musicMuted_; }
    void PlayThunder();
    void StopAllLoops() noexcept;
    void Shutdown();

private:
    void PreloadFile(std::string_view key, std::string_view filename);
    void PlayOneShot(std::string_view key, std::string_view filename, float volume, float pitch = 1.0f,
                     bgl::audio::AudioBus bus = bgl::audio::AudioBus::Sfx);
    void EnsureLoop(std::string_view id, std::string_view filename, float volume, float pitch = 1.0f,
                    bgl::audio::AudioBus bus = bgl::audio::AudioBus::Sfx);

    bgl::audio::SoundEngine* engine_{nullptr};
    std::string audioDir_{};
    bool ready_{false};
    bool musicMuted_{false};
    bool finalLapPlayed_{false};

    float masterVol_{0.85f};
    float engineVol_{1.0f};
    float sfxVol_{1.0f};
    float uiVol_{0.9f};
    float musicVol_{0.24f};

    float smoothRpm_{0.1f};
    float smoothEngVol_{0.35f};

    float gearShiftCd_{0.0f};
    float wallImpactCd_{0.0f};
    float boostIgniteCd_{0.0f};
    float exitBoostCd_{0.0f};
    float boostPadCd_{0.0f};
    float wrongWayCd_{0.0f};
};

} // namespace racer::render

#endif // RACER_RENDER_RACERAUDIO_HPP