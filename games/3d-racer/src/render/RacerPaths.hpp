/**
 * @file RacerPaths.hpp
 * @brief Working-directory-independent path resolver strictly scoped to games/3d-racer.
 */
#ifndef RACER_RENDER_RACERPATHS_HPP
#define RACER_RENDER_RACERPATHS_HPP

#include <array>
#include <filesystem>
#include <string>
#include <string_view>

namespace racer::render {

[[nodiscard]] inline std::string ResolveGamePath(std::string_view relativePath) {
    namespace fs = std::filesystem;
    const fs::path rel{relativePath};
    if (fs::exists(rel)) {
        return rel.string();
    }
    const std::array<fs::path, 4> prefixes{
        fs::path{"games/3d-racer"},
        fs::path{"../games/3d-racer"},
        fs::path{"../../games/3d-racer"},
        fs::path{".."},
    };
    for (const auto& prefix : prefixes) {
        const fs::path candidate{prefix / rel};
        if (fs::exists(candidate)) {
            return candidate.string();
        }
    }
    return std::string{relativePath};
}

} // namespace racer::render

#endif // RACER_RENDER_RACERPATHS_HPP
