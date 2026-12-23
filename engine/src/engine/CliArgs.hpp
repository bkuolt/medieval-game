/**
 * @file CliArgs.hpp
 * @brief Shared CLI option parser for native bgl-engine apps and games.
 */
#ifndef BGL_ENGINE_CLIARGS_HPP
#define BGL_ENGINE_CLIARGS_HPP

#include "core/Types.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bgl::engine {

/**
 * @struct CommonCliOptions
 * @brief Standard runtime flags shared across `medieval_game`, `3d_racer`, and `bgl::App` tools.
 */
struct CommonCliOptions {
    uint32_t width{1280};
    uint32_t height{720};
    core::BackendType backend{core::BackendType::Auto};
    bool headless{false};
    bool enableValidation{false};
    uint64_t maxFrames{0};
    std::string screenshotPath{};
    std::string logLevel{"info"};
    bool showHelp{false};
    bool showVersion{false};
    std::vector<std::string_view> remainingArgs{}; ///< App-specific flags and positional arguments in original order.
};

/**
 * @brief Parses shared engine CLI flags (`--width/-w`, `--height/-H`, `--backend/-b`, `--headless`, `--validation`,
 *        `--frames`, `--screenshot`, `--log-level/-l`, `--help/-h`, `--version/-v`).
 * @param defaultScreenshotFrames Default `--frames` count applied when `--screenshot` is passed without `--frames`.
 */
[[nodiscard]] CommonCliOptions ParseCommonCliArgs(int argc, char** argv, uint64_t defaultScreenshotFrames = 10);

} // namespace bgl::engine

#endif // BGL_ENGINE_CLIARGS_HPP

