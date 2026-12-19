/**
 * @file AudioAdapter.hpp
 * @brief Translates sim::AudioEvent queue and weather state into bgl::audio::SoundEngine 3D playback.
 */
#ifndef MEDIEVAL_RENDER_AUDIOADAPTER_HPP
#define MEDIEVAL_RENDER_AUDIOADAPTER_HPP

#include "audio/SoundEngine.hpp"
#include "sim/GameTypes.hpp"
#include <span>
#include <string>
#include <unordered_set>

namespace medieval::render {

class AudioAdapter {
public:
    void ProcessEvents(bgl::audio::SoundEngine& soundEngine,
                       std::span<const sim::AudioEvent> events,
                       sim::WeatherKind weather,
                       const glm::vec3& cameraPos);

private:
    bool rainPlaying_{false};
    std::unordered_set<std::string> missingWarned_{};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_AUDIOADAPTER_HPP
