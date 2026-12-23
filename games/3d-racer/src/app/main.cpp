/**
 * @file main.cpp
 * @brief CLI entry point for the 3D Arcade Racer (supports --track, --car, --weather, --time, --rt, --headless,
 *        --frames, --screenshot, --backend).
 */
#include "app/RacerApp.hpp"
#include "core/CrashHandler.hpp"
#include "core/Log.hpp"
#include <charconv>
#include <cstdint>
#include <string_view>

namespace {

bool ParseU64(std::string_view sv, uint64_t& out) noexcept {
    const auto [ptr, ec]{std::from_chars(sv.data(), sv.data() + sv.size(), out)};
    return ec == std::errc{} && ptr == sv.data() + sv.size();
}

racer::app::RacerAppConfig ParseArgs(int argc, char** argv) {
    racer::app::RacerAppConfig cfg{};
    for (int i{1}; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--headless") {
            cfg.headless = true;
        } else if (arg == "--windowed") {
            cfg.fullscreen = false;
        } else if (arg == "--no-vsync") {
            cfg.vsync = false;
        } else if (arg == "--msaa" && i + 1 < argc) {
            uint64_t m{0};
            if (ParseU64(argv[++i], m) && (m == 1 || m == 2 || m == 4)) {
                cfg.msaaSamples = static_cast<uint32_t>(m);
            }
        } else if (arg == "--quality" && i + 1 < argc) {
            const std::string_view val{argv[++i]};
            if (val == "low") {
                cfg.qualityPreset = racer::app::QualityPreset::LowWasm;
            } else if (val == "high") {
                cfg.qualityPreset = racer::app::QualityPreset::RealisticHigh;
            } else if (val == "ultra") {
                cfg.qualityPreset = racer::app::QualityPreset::Ultra;
            } else {
                cfg.qualityPreset = racer::app::QualityPreset::BalancedWebGpu;
            }
        } else if (arg == "--validation") {
            cfg.enableValidation = true;
        } else if (arg == "--no-focus-pause") {
            cfg.pauseOnFocusLost = false;
        } else if (arg == "--rt") {
            cfg.enableRayTracing = true;
        } else if (arg == "--reverse") {
            cfg.reverseTrack = true;
        } else if (arg == "--backend" && i + 1 < argc) {
            const std::string_view val{argv[++i]};
            if (val == "vulkan") {
                cfg.backend = bgl::core::BackendType::Vulkan;
            } else if (val == "webgpu") {
                cfg.backend = bgl::core::BackendType::WebGpu;
            } else {
                cfg.backend = bgl::core::BackendType::Auto;
            }
        } else if (arg == "--weather" && i + 1 < argc) {
            const std::string_view val{argv[++i]};
            cfg.initialRain = (val == "rain" || val == "storm");
        } else if (arg == "--time" && i + 1 < argc) {
            const std::string_view val{argv[++i]};
            if (val == "sunset" || val == "golden") {
                cfg.initialTimeMode = racer::app::TimeOfDayMode::GoldenSunset;
            } else if (val == "night" || val == "neon") {
                cfg.initialTimeMode = racer::app::TimeOfDayMode::NightNeon;
            } else {
                cfg.initialTimeMode = racer::app::TimeOfDayMode::Day;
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
                cfg.maxFrames = 12;
            }
        } else if (arg == "--track" && i + 1 < argc) {
            cfg.trackPath = argv[++i];
        } else if (arg == "--car" && i + 1 < argc) {
            cfg.carPath = argv[++i];
        }
    }
    return cfg;
}

} // namespace

int main(int argc, char** argv) {
    bgl::core::InstallCrashHandler();
    const racer::app::RacerAppConfig cfg{ParseArgs(argc, argv)};
    racer::app::RacerApp app{};
    if (auto res{app.Initialize(cfg)}; !res) {
        BGL_LOG_ERROR("Failed to initialize 3d_racer: {}", res.error());
        return 1;
    }
    const int exitCode{app.Run()};
    app.Shutdown();
    return exitCode;
}
