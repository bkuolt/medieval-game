/**
 * @file FileWatcher.hpp
 * @brief Reusable polling filesystem modification watcher for configs, shaders, and data assets.
 */
#ifndef BGL_CORE_FILEWATCHER_HPP
#define BGL_CORE_FILEWATCHER_HPP

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace bgl::core {

/**
 * @class FileWatcher
 * @brief Tracks file existence and last-write timestamps with error-code-safe polling.
 */
class FileWatcher {
public:
    explicit FileWatcher(float pollIntervalSec = 0.5f) noexcept;

    void SetPollInterval(float seconds) noexcept;
    [[nodiscard]] float GetPollInterval() const noexcept { return pollIntervalSec_; }

    /**
     * @brief Registers or updates a watched path under `id`, snapshotting its initial timestamp.
     */
    void Watch(std::string id, std::filesystem::path path);

    /**
     * @brief Stops watching the entry matching `id`.
     */
    void Unwatch(std::string_view id);

    /**
     * @brief Clears all watched entries and resets the poll timer.
     */
    void Clear() noexcept;

    /**
     * @brief Advances the internal poll timer by `dt` seconds and returns IDs of changed files when elapsed.
     */
    [[nodiscard]] std::vector<std::string> PollChanged(float dt);

    /**
     * @brief Immediately inspects all watched files regardless of poll interval.
     */
    [[nodiscard]] std::vector<std::string> PollNow();

    [[nodiscard]] size_t WatchedCount() const noexcept { return entries_.size(); }

private:
    struct Entry {
        std::string id{};
        std::filesystem::path path{};
        bool existedOnDisk{false};
        std::filesystem::file_time_type lastWriteTime{};
    };

    float pollIntervalSec_{0.5f};
    float pollTimerSec_{0.0f};
    std::vector<Entry> entries_{};
};

} // namespace bgl::core

#endif // BGL_CORE_FILEWATCHER_HPP
