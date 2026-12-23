/**
 * @file GpuTextureUtils.hpp
 * @brief Reusable 2D GPU texture loading helpers with exact sRGB-linear mipmap generation.
 */
#ifndef BGL_GPU_GPUTEXTUREUTILS_HPP
#define BGL_GPU_GPUTEXTUREUTILS_HPP

#include "core/Types.hpp"
#include "rhi/Descriptors.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace bgl::gpu {

/**
 * @struct Texture2DLoadOptions
 * @brief Upload and sampling configuration for `LoadTexture2DFromMemory` / `LoadTexture2DFromUri`.
 */
struct Texture2DLoadOptions {
    std::string_view label{"Texture2D"};
    bool srgb{true};
    bool generateMips{true};
    rhi::AddressMode addressMode{rhi::AddressMode::Repeat};
    uint16_t maxAnisotropy{16};
};

/**
 * @struct LoadedTexture2D
 * @brief Owning GPU texture, default view, and sampler produced by `GpuTextureUtils`.
 */
struct LoadedTexture2D {
    rhi::UniqueTexture texture{};
    rhi::UniqueTextureView view{};
    rhi::UniqueSampler sampler{};
    uint32_t width{0};
    uint32_t height{0};
    uint32_t mipLevels{1};
};

/**
 * @brief Downsamples one RGBA8 mip level. When `srgb == true`, RGB channels are averaged in linear space.
 */
[[nodiscard]] std::vector<uint8_t> DownsampleRgba8MipLevel(std::span<const uint8_t> src, uint32_t srcW, uint32_t srcH,
                                                           uint32_t dstW, uint32_t dstH, bool srgb);

/**
 * @brief Decodes encoded image bytes (PNG/JPEG/WebP), generates optional sRGB-correct mip chain, and uploads to GPU.
 */
[[nodiscard]] core::Result<LoadedTexture2D> LoadTexture2DFromMemory(rhi::Device* device,
                                                                    std::span<const uint8_t> encodedBytes,
                                                                    std::string_view formatHint = {},
                                                                    const Texture2DLoadOptions& opts = {});

/**
 * @brief Loads an image from a local path, VFS URI (`medieval://...`, `racer://...`), or URL and uploads it to GPU.
 */
[[nodiscard]] core::Result<LoadedTexture2D> LoadTexture2DFromUri(rhi::Device* device, std::string_view uriOrPath,
                                                                 const Texture2DLoadOptions& opts = {});

} // namespace bgl::gpu

#endif // BGL_GPU_GPUTEXTUREUTILS_HPP