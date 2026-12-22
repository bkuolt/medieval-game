/**
 * @file ShaderLoader.hpp
 * @brief Loads self-contained WGSL + precompiled SPIR-V shaders from games/3d-racer/src/render/shaders/.
 */
#ifndef RACER_RENDER_SHADERLOADER_HPP
#define RACER_RENDER_SHADERLOADER_HPP

#include "core/Types.hpp"
#include "gpu/Handle.hpp"
#include "gpu/ShaderManager.hpp"
#include "render/RacerPaths.hpp"
#include "rhi/Device.hpp"
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace racer::render {

[[nodiscard]] inline bgl::core::Result<bgl::gpu::ShaderModuleHandle> LoadRacerShader(bgl::rhi::Device* device,
                                                                                     std::string_view shaderFileName,
                                                                                     std::string_view label,
                                                                                     bool validateScope = false) {
    const std::string path{ResolveGamePath(std::format("src/render/shaders/{}", shaderFileName))};
    std::ifstream ifs{path, std::ios::binary};
    if (!ifs.is_open()) {
        return std::unexpected(std::format("Failed to open racer WGSL shader '{}'", path));
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    const std::string source{ss.str()};

    std::vector<uint32_t> spirvWords{};
    const std::filesystem::path wgslPath{path};
    const std::filesystem::path spvPath{wgslPath.parent_path() / "spirv" / (wgslPath.stem().string() + ".spv")};
    if (std::filesystem::exists(spvPath)) {
        std::ifstream spvFile{spvPath, std::ios::binary | std::ios::ate};
        if (spvFile.is_open()) {
            const std::streamsize byteSize{spvFile.tellg()};
            if (byteSize > 0 && (byteSize % 4) == 0) {
                spvFile.seekg(0, std::ios::beg);
                spirvWords.resize(static_cast<size_t>(byteSize) / 4u);
                spvFile.read(reinterpret_cast<char*>(spirvWords.data()), byteSize);
            }
        }
    }

    return bgl::gpu::ShaderManager::CompileShaderModule(device, source, spirvWords, label, validateScope);
}

} // namespace racer::render

#endif // RACER_RENDER_SHADERLOADER_HPP
