/**
 * @file Vfs.cpp
 * @brief Implementation of bgl::core::Vfs virtual mountpoints and safe file reading.
 */
#include "core/Vfs.hpp"
#include <algorithm>
#include <fstream>
#include <mutex>
#include <system_error>

namespace bgl::core {

Vfs& Vfs::Instance() {
    static Vfs s_instance{};
    return s_instance;
}

std::string Vfs::NormalizePrefix(std::string_view prefix) {
    std::string out{prefix};
    while (!out.empty() && out.back() == '/') {
        out.pop_back();
    }
    if (!out.empty() && out.find("://") == std::string::npos && out.back() != ':') {
        out.push_back('/');
    } else if (out.ends_with(":")) {
        out.append("//");
    } else if (out.find("://") != std::string::npos && !out.ends_with("://")) {
        out.push_back('/');
    }
    return out;
}

std::optional<std::filesystem::path> Vfs::SafeJoin(const std::filesystem::path& root, std::string_view relPath) {
    if (relPath.find('\0') != std::string_view::npos) {
        return std::nullopt;
    }
    while (!relPath.empty() && (relPath.front() == '/' || relPath.front() == '\\')) {
        relPath.remove_prefix(1);
    }
    const std::filesystem::path rel{std::filesystem::path{relPath}.lexically_normal()};
    if (rel.is_absolute()) {
        return std::nullopt;
    }
    for (const auto& part : rel) {
        if (part == "..") {
            return std::nullopt;
        }
    }
    return (root / rel).lexically_normal();
}

std::optional<std::filesystem::path> Vfs::FindProjectRoot(std::string_view markerRelPath) {
    if (markerRelPath.empty()) {
        return std::nullopt;
    }
    std::error_code ec{};
    std::filesystem::path cur{std::filesystem::current_path(ec)};
    if (ec || cur.empty()) {
        return std::nullopt;
    }
    for (int depth{0}; depth < 8; ++depth) {
        const std::filesystem::path candidate{cur / markerRelPath};
        if (std::filesystem::exists(candidate, ec) && !ec) {
            return cur.lexically_normal();
        }
        const std::filesystem::path parent{cur.parent_path()};
        if (parent.empty() || parent == cur) {
            break;
        }
        cur = parent;
    }
    return std::nullopt;
}

bool Vfs::MountProjectDefaults(std::string_view appPrefix, std::string_view appRelDir, int priority) {
    const auto root{FindProjectRoot()};
    if (!root) {
        return false;
    }
    bool mountedAny{false};
    std::error_code ec{};
    const std::filesystem::path engineDir{*root / "engine"};
    if (std::filesystem::is_directory(engineDir, ec) && !ec) {
        Mount("engine://", engineDir, 5);
        mountedAny = true;
    }
    const std::filesystem::path engineAssetsDir{engineDir / "assets"};
    if (std::filesystem::is_directory(engineAssetsDir, ec) && !ec) {
        Mount("assets://", engineAssetsDir, 5);
        mountedAny = true;
    }
    if (!appPrefix.empty() && !appRelDir.empty()) {
        const std::filesystem::path appDir{*root / appRelDir};
        if (std::filesystem::is_directory(appDir, ec) && !ec) {
            Mount(appPrefix, appDir, priority);
            mountedAny = true;
        }
    }
    return mountedAny;
}

void Vfs::Mount(std::string_view prefix, std::filesystem::path rootDir, int priority) {
    const std::string normPrefix{NormalizePrefix(prefix)};
    if (normPrefix.empty()) {
        return;
    }
    std::unique_lock lock{mutex_};
    mounts_.push_back(MountEntry{
        .prefix = normPrefix,
        .rootDir = std::move(rootDir).lexically_normal(),
        .priority = priority,
    });
    std::stable_sort(mounts_.begin(), mounts_.end(), [](const MountEntry& a, const MountEntry& b) {
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.prefix.size() > b.prefix.size();
    });
}

void Vfs::Unmount(std::string_view prefix) {
    const std::string normPrefix{NormalizePrefix(prefix)};
    std::unique_lock lock{mutex_};
    std::erase_if(mounts_, [&](const MountEntry& m) { return m.prefix == normPrefix; });
}

void Vfs::Clear() {
    std::unique_lock lock{mutex_};
    mounts_.clear();
}

std::optional<std::filesystem::path> Vfs::Resolve(std::string_view virtualPath) const {
    if (virtualPath.empty()) {
        return std::nullopt;
    }
    std::shared_lock lock{mutex_};
    std::optional<std::filesystem::path> firstCandidate{};
    std::error_code ec{};
    for (const auto& m : mounts_) {
        if (!virtualPath.starts_with(m.prefix)) {
            continue;
        }
        const std::string_view rel{virtualPath.substr(m.prefix.size())};
        const auto joined{SafeJoin(m.rootDir, rel)};
        if (!joined) {
            continue;
        }
        if (!firstCandidate) {
            firstCandidate = joined;
        }
        if (std::filesystem::exists(*joined, ec) && !ec) {
            return joined;
        }
    }
    return firstCandidate;
}

bool Vfs::Exists(std::string_view virtualPath) const {
    const auto resolved{Resolve(virtualPath)};
    if (!resolved) {
        return false;
    }
    std::error_code ec{};
    return std::filesystem::is_regular_file(*resolved, ec) && !ec;
}

Result<std::vector<uint8_t>> Vfs::ReadBytes(std::string_view virtualPath) const {
    const auto resolved{Resolve(virtualPath)};
    if (!resolved) {
        return std::unexpected("VFS: no matching mountpoint or unsafe path: " + std::string{virtualPath});
    }
    std::error_code ec{};
    if (!std::filesystem::is_regular_file(*resolved, ec) || ec) {
        return std::unexpected("VFS: file does not exist: " + resolved->string());
    }
    std::ifstream file{*resolved, std::ios::binary | std::ios::ate};
    if (!file.is_open()) {
        return std::unexpected("VFS: failed to open file: " + resolved->string());
    }
    const std::streamsize sz{file.tellg()};
    if (sz < 0) {
        return std::unexpected("VFS: failed to determine file size: " + resolved->string());
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> data(static_cast<size_t>(sz));
    if (sz > 0 && !file.read(reinterpret_cast<char*>(data.data()), sz)) {
        return std::unexpected("VFS: failed to read file: " + resolved->string());
    }
    return data;
}

Result<std::string> Vfs::ReadText(std::string_view virtualPath) const {
    auto bytes{ReadBytes(virtualPath)};
    if (!bytes) {
        return std::unexpected(bytes.error());
    }
    return std::string{reinterpret_cast<const char*>(bytes->data()), bytes->size()};
}

} // namespace bgl::core
