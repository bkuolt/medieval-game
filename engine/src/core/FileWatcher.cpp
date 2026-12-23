/**
 * @file FileWatcher.cpp
 * @brief Implementation of bgl::core::FileWatcher polling timestamp tracker.
 */
#include "core/FileWatcher.hpp"
#include <algorithm>
#include <system_error>

namespace bgl::core {

FileWatcher::FileWatcher(float pollIntervalSec) noexcept : pollIntervalSec_{std::max(0.0f, pollIntervalSec)} {}

void FileWatcher::SetPollInterval(float seconds) noexcept {
    pollIntervalSec_ = std::max(0.0f, seconds);
}

void FileWatcher::Watch(std::string id, std::filesystem::path path) {
    std::error_code ec{};
    const bool exists{!path.empty() && std::filesystem::exists(path, ec) && !ec};
    std::filesystem::file_time_type mtime{};
    if (exists) {
        mtime = std::filesystem::last_write_time(path, ec);
        if (ec) {
            mtime = {};
        }
    }

    auto it{std::find_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.id == id; })};
    if (it != entries_.end()) {
        it->path = std::move(path);
        it->existedOnDisk = exists;
        it->lastWriteTime = mtime;
    } else {
        entries_.push_back(Entry{
            .id = std::move(id),
            .path = std::move(path),
            .existedOnDisk = exists,
            .lastWriteTime = mtime,
        });
    }
    pollTimerSec_ = 0.0f;
}

void FileWatcher::Unwatch(std::string_view id) {
    std::erase_if(entries_, [id](const Entry& e) { return e.id == id; });
}

void FileWatcher::Clear() noexcept {
    entries_.clear();
    pollTimerSec_ = 0.0f;
}

std::vector<std::string> FileWatcher::PollChanged(float dt) {
    if (dt > 0.0f) {
        pollTimerSec_ += dt;
    }
    if (pollTimerSec_ < pollIntervalSec_) {
        return {};
    }
    pollTimerSec_ = 0.0f;
    return PollNow();
}

std::vector<std::string> FileWatcher::PollNow() {
    std::vector<std::string> changed{};
    std::error_code ec{};
    for (auto& e : entries_) {
        if (e.path.empty()) {
            continue;
        }
        ec.clear();
        const bool nowExists{std::filesystem::exists(e.path, ec) && !ec};
        if (nowExists != e.existedOnDisk) {
            e.existedOnDisk = nowExists;
            if (nowExists) {
                ec.clear();
                const auto mtime{std::filesystem::last_write_time(e.path, ec)};
                if (!ec) {
                    e.lastWriteTime = mtime;
                }
            }
            changed.push_back(e.id);
        } else if (nowExists) {
            ec.clear();
            const auto mtime{std::filesystem::last_write_time(e.path, ec)};
            if (!ec && mtime != e.lastWriteTime) {
                e.lastWriteTime = mtime;
                changed.push_back(e.id);
            }
        }
    }
    return changed;
}

} // namespace bgl::core
