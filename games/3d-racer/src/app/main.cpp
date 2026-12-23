/**
 * @file main.cpp
 * @brief CLI entry point for the 3D Arcade Racer (reuses `bgl::engine::ParseCommonCliArgs`).
 */
#include "app/RacerApp.hpp"
#include "core/CrashHandler.hpp"
#include "core/Log.hpp"
#include "engine/CliArgs.hpp"
#include <charconv>
#include <cstdint>
#include <string_view>

namespace {

bool ParseU64(std::string_view sv, uint64_t& out) noexcept {
    const auto [ptr, ec]{std::from_chars(sv.data(), sv.data() + sv.size(), out)};
    return ec == std::errc{} && ptr == sv.data() + sv.size();
}

racer::app::RacerAppConfig ParseArgs(int argc, char** argv) {
    const auto common{bgl::engine::ParseCommonCliArgs(argc, argv, 12)};
    racer::app::RacerAppConfig cfg{};
    cfg.width = common.width;
    cfg.height = common.height;
    cfg.backend = (common.backend == bgl::core::BackendType::Auto) ? bgl::core::BackendType::WebGpu : common.backend;
    cfg.headless = common.headless;
    cfg.enableValidation = common.enableValidation;
    cfg.maxFrames = common.maxFrames;
    cfg.screenshotPath = common.screenshotPath;

    const auto& args{common.remainingArgs};
    for (size_t i{0}; i < args.size(); ++i) {
        const std::string_view arg{args[i]};
        if (arg == "--windowed") {
            cfg.fullscreen = false;
        } else if (arg == "--no-vsync") {
            cfg.vsync = false;
        } else if (arg == "--msaa" && i + 1 < args.size()) {
            uint64_t m{0};
            if (ParseU64(args[++i], m) && (m == 1 || m == 2 || m == 4)) {
                cfg.msaaSamples = static_cast<uint32_t>(m);
            }
        } else if (arg == "--quality" && i + 1 < args.size()) {
            const std::string_view val{args[++i]};
            if (val == "low") {
                cfg.qualityPreset = racer::app::QualityPreset::LowWasm;
            } else if (val == "high") {
                cfg.qualityPreset = racer::app::QualityPreset::RealisticHigh;
            } else if (val == "ultra") {
                cfg.qualityPreset = racer::app::QualityPreset::Ultra;
            } else {
                cfg.qualityPreset = racer::app::QualityPreset::BalancedWebGpu;
            }
        } else if (arg == "--no-focus-pause") {
            cfg.pauseOnFocusLost = false;
        } else if (arg == "--rt") {
            cfg.enableRayTracing = true;
        } else if (arg == "--reverse") {
            cfg.reverseTrack = true;
        } else if (arg == "--weather" && i + 1 < args.size()) {
            const std::string_view val{args[++i]};
            cfg.initialRain = (val == "rain" || val == "storm");
        } else if (arg == "--time" && i + 1 < args.size()) {
            const std::string_view val{args[++i]};
            if (val == "sunset" || val == "golden") {
                cfg.initialTimeMode = racer::app::TimeOfDayMode::GoldenSunset;
            } else if (val == "night" || val == "neon") {
                cfg.initialTimeMode = racer::app::TimeOfDayMode::NightNeon;
            } else {
                cfg.initialTimeMode = racer::app::TimeOfDayMode::Day;
            }
        } else if (arg == "--track" && i + 1 < args.size()) {
            cfg.trackPath = std::string{args[++i]};
        } else if (arg == "--car" && i + 1 < args.size()) {
            cfg.carPath = std::string{args[++i]};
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
