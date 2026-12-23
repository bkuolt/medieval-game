/**
 * @file CliArgs.cpp
 * @brief Implementation of shared engine command-line parsing (`ParseCommonCliArgs`).
 */
#include "engine/CliArgs.hpp"
#include <charconv>

namespace bgl::engine {

namespace {

[[nodiscard]] bool ParseU64(std::string_view sv, uint64_t& out) noexcept {
    if (sv.empty()) {
        return false;
    }
    const auto [ptr, ec]{std::from_chars(sv.data(), sv.data() + sv.size(), out)};
    return ec == std::errc{} && ptr == sv.data() + sv.size();
}

} // namespace

CommonCliOptions ParseCommonCliArgs(int argc, char** argv, uint64_t defaultScreenshotFrames) {
    CommonCliOptions opts{};
    if (argc <= 1 || !argv) {
        return opts;
    }

    bool explicitFrames{false};
    bool endOfOptions{false};

    for (int i{1}; i < argc; ++i) {
        if (!argv[i]) {
            continue;
        }
        const std::string_view raw{argv[i]};
        if (endOfOptions) {
            opts.remainingArgs.push_back(raw);
            continue;
        }
        if (raw == "--") {
            endOfOptions = true;
            opts.remainingArgs.push_back(raw);
            continue;
        }

        std::string_view flag{raw};
        std::string_view inlineVal{};
        bool hasInline{false};
        if (raw.starts_with("--")) {
            if (const size_t eq{raw.find('=')}; eq != std::string_view::npos) {
                flag = raw.substr(0, eq);
                inlineVal = raw.substr(eq + 1);
                hasInline = true;
            }
        }

        auto nextValue = [&]() -> std::string_view {
            if (hasInline) {
                return inlineVal;
            }
            if (i + 1 < argc && argv[i + 1]) {
                return std::string_view{argv[++i]};
            }
            return {};
        };

        if (flag == "--headless") {
            opts.headless = true;
        } else if (flag == "--validation") {
            opts.enableValidation = true;
        } else if (flag == "-h" || flag == "--help") {
            opts.showHelp = true;
        } else if (flag == "-v" || flag == "--version") {
            opts.showVersion = true;
        } else if (flag == "-b" || flag == "--backend") {
            const std::string_view val{nextValue()};
            if (const auto parsed{core::ParseBackendType(val)}) {
                opts.backend = *parsed;
            } else {
                opts.backend = core::BackendType::Auto;
            }
        } else if (flag == "-w" || flag == "--width") {
            uint64_t w{0};
            if (ParseU64(nextValue(), w) && w >= 64u && w <= 16384u) {
                opts.width = static_cast<uint32_t>(w);
            }
        } else if (flag == "-H" || flag == "--height") {
            uint64_t h{0};
            if (ParseU64(nextValue(), h) && h >= 64u && h <= 16384u) {
                opts.height = static_cast<uint32_t>(h);
            }
        } else if (flag == "--frames") {
            uint64_t f{0};
            if (ParseU64(nextValue(), f)) {
                opts.maxFrames = f;
                explicitFrames = true;
            }
        } else if (flag == "--screenshot") {
            const std::string_view path{nextValue()};
            if (!path.empty()) {
                opts.screenshotPath = std::string{path};
                opts.headless = true;
            }
        } else if (flag == "-l" || flag == "--log-level") {
            const std::string_view lvl{nextValue()};
            if (!lvl.empty()) {
                opts.logLevel = std::string{lvl};
            }
        } else {
            opts.remainingArgs.push_back(raw);
        }
    }

    if (!opts.screenshotPath.empty() && !explicitFrames && opts.maxFrames == 0) {
        opts.maxFrames = defaultScreenshotFrames;
    }

    return opts;
}

} // namespace bgl::engine
