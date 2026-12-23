/**
 * @file Vfs.hpp
 * @brief Virtual File System mapping scheme/prefix mountpoints (e.g. `assets://`) to filesystem directories.
 */
#ifndef BGL_CORE_VFS_HPP
#define BGL_CORE_VFS_HPP

#include "core/Types.hpp"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

namespace bgl::core {

/**
 * @class Vfs
 * @brief Thread-safe virtual path resolver with priority-sorted mountpoints and traversal guards.
 */
class Vfs {
public:
    static Vfs& Instance();

    /**
     * @brief Searches upwards from `std::filesystem::current_path()` for a directory containing `markerRelPath`.
     */
    [[nodiscard]] static std::optional<std::filesystem::path>
    FindProjectRoot(std::string_view markerRelPath = "engine/CMakeLists.txt");

    /**
     * @brief Mounts `"engine://"` onto `<root>/engine`, `"assets://"` onto `<root>/engine/assets`,
     *        and optionally `appPrefix` onto `<root>/<appRelDir>`.
     * @return `true` if at least one mountpoint was registered.
     */
    bool MountProjectDefaults(std::string_view appPrefix = {}, std::string_view appRelDir = {}, int priority = 10);

    /**
     * @brief Mounts a virtual prefix (e.g. `"assets://"`) onto `rootDir`. Higher priority wins on overlap.
     */
    void Mount(std::string_view prefix, std::filesystem::path rootDir, int priority = 0);

    /**
     * @brief Unmounts all entries matching `prefix`.
     */
    void Unmount(std::string_view prefix);

    /**
     * @brief Clears all mounted prefixes.
     */
    void Clear();

    /**
     * @brief Resolves a virtual path to an existing (or primary-mount) filesystem path, rejecting `..` escapes.
     */
    [[nodiscard]] std::optional<std::filesystem::path> Resolve(std::string_view virtualPath) const;

    /**
     * @brief Checks whether `virtualPath` resolves to an existing regular file on a mounted root.
     */
    [[nodiscard]] bool Exists(std::string_view virtualPath) const;

    /**
     * @brief Reads the full binary contents of a mounted file.
     */
    [[nodiscard]] Result<std::vector<uint8_t>> ReadBytes(std::string_view virtualPath) const;

    /**
     * @brief Reads the full UTF-8 text contents of a mounted file.
     */
    [[nodiscard]] Result<std::string> ReadText(std::string_view virtualPath) const;

private:
    struct MountEntry {
        std::string prefix{};
        std::filesystem::path rootDir{};
        int priority{0};
    };

    Vfs() = default;

    [[nodiscard]] static std::string NormalizePrefix(std::string_view prefix);
    [[nodiscard]] static std::optional<std::filesystem::path> SafeJoin(const std::filesystem::path& root,
                                                                       std::string_view relPath);

    mutable std::shared_mutex mutex_{};
    std::vector<MountEntry> mounts_{};
};

} // namespace bgl::core

#endif // BGL_CORE_VFS_HPP

