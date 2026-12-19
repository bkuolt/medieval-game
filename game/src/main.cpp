/**
 * @file main.cpp
 * @brief CLI entry point for the native SDL2 medieval settlement game prototype.
 */
#include "MedievalApp.hpp"
#include "core/Log.hpp"
#include <charconv>
#include <cstdint>
#include <string_view>

namespace {

bool ParseU64(std::string_view sv, uint64_t& out) noexcept {
    const auto [ptr, ec]{std::from_chars(sv.data(), sv.data() + sv.size(), out)};
    return ec == std::errc{} && ptr == sv.data() + sv.size();
}

medieval::MedievalAppConfig ParseArgs(int argc, char** argv) {
    medieval::MedievalAppConfig cfg{};
    for (int i{1}; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--headless") {
            cfg.headless = true;
        } else if (arg == "--validation") {
            cfg.enableValidation = true;
        } else if (arg == "--instant-build") {
            cfg.instantBuild = true;
        } else if (arg == "--backend" && i + 1 < argc) {
            const std::string_view val{argv[++i]};
            if (val == "vulkan") {
                cfg.backend = bgl::core::BackendType::Vulkan;
            } else if (val == "webgpu") {
                cfg.backend = bgl::core::BackendType::WebGpu;
            } else {
                cfg.backend = bgl::core::BackendType::Auto;
            }
        } else if (arg == "--frames" && i + 1 < argc) {
            uint64_t frames{0};
            if (ParseU64(argv[++i], frames)) {
                cfg.maxFrames = frames;
            }
        } else if (arg == "--width" && i + 1 < argc) {
            uint64_t w{0};
            if (ParseU64(argv[++i], w) && w > 0) {
                cfg.width = static_cast<uint32_t>(w);
            }
        } else if (arg == "--height" && i + 1 < argc) {
            uint64_t h{0};
            if (ParseU64(argv[++i], h) && h > 0) {
                cfg.height = static_cast<uint32_t>(h);
            }
        } else if (arg == "--screenshot" && i + 1 < argc) {
            cfg.screenshotPath = argv[++i];
            cfg.headless = true;
            if (cfg.maxFrames == 0) {
                cfg.maxFrames = 6;
            }
        }
    }
    return cfg;
}

} // namespace

int main(int argc, char** argv) {
    const medieval::MedievalAppConfig cfg{ParseArgs(argc, argv)};
    medieval::MedievalApp app{};
    if (auto res{app.Initialize(cfg)}; !res) {
        BGL_LOG_ERROR("Failed to initialize MedievalApp: {}", res.error());
        return 1;
    }
    const int exitCode{app.Run()};
    app.Shutdown();
    return exitCode;
}
