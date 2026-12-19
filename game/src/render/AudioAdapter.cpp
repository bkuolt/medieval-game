/**
 * @file AudioAdapter.cpp
 * @brief Implementation of 3D spatial audio event dispatch on bgl::audio::SoundEngine.
 */
#include "render/AudioAdapter.hpp"
#include "core/Log.hpp"
#include "render/PrefabRegistry.hpp"
#include <filesystem>

namespace medieval::render {

void AudioAdapter::ProcessEvents(bgl::audio::SoundEngine& soundEngine,
                                 std::span<const sim::AudioEvent> events,
                                 sim::WeatherKind weather,
                                 const glm::vec3& cameraPos) {
    if (!soundEngine.IsInitialized()) {
        return;
    }

    for (const auto& ev : events) {
        if (ev.kind == sim::AudioEvent::Kind::StopSfx) {
            soundEngine.StopSound(ev.soundId);
            continue;
        }
        if (ev.kind == sim::AudioEvent::Kind::PlaySfx3D) {
            const std::string path{ResolveAssetPath("game/assets/audio/" + ev.soundId + ".wav")};
            if (!std::filesystem::exists(path)) {
                if (missingWarned_.insert(ev.soundId).second) {
                    BGL_LOG_WARN("Audio file missing (skipping): {}", path);
                }
                continue;
            }
            (void)soundEngine.PlaySound3D(ev.soundId, path, ev.worldPos, ev.loop);
        }
    }

    if (weather == sim::WeatherKind::Rain) {
        const std::string rainPath{ResolveAssetPath("game/assets/audio/rain_loop.wav")};
        if (!rainPlaying_ && std::filesystem::exists(rainPath)) {
            if (soundEngine.PlaySound3D("rain_ambience", rainPath, cameraPos, true)) {
                rainPlaying_ = true;
            }
        } else if (rainPlaying_) {
            soundEngine.SetEmitterPosition("rain_ambience", cameraPos);
        }
    } else if (rainPlaying_) {
        soundEngine.StopSound("rain_ambience");
        rainPlaying_ = false;
    }
}

} // namespace medieval::render
