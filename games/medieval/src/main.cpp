/**
 * @file main.cpp
 * @brief CLI entry point for the native SDL2 medieval settlement game prototype.
 */
#include "MedievalApp.hpp"
#include "core/Log.hpp"
#include "engine/CliArgs.hpp"
#include <string_view>

namespace {

medieval::MedievalAppConfig ParseArgs(int argc, char** argv) {
    const auto common{bgl::engine::ParseCommonCliArgs(argc, argv, 6)};
    medieval::MedievalAppConfig cfg{};
    cfg.width = common.width;
    cfg.height = common.height;
    cfg.backend = (common.backend == bgl::core::BackendType::Auto) ? bgl::core::BackendType::WebGpu : common.backend;
    cfg.headless = common.headless;
    cfg.enableValidation = common.enableValidation;
    cfg.maxFrames = common.maxFrames;
    cfg.screenshotPath = common.screenshotPath;

    for (std::string_view arg : common.remainingArgs) {
        if (arg == "--instant-build") {
            cfg.instantBuild = true;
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
