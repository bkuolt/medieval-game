/**
 * @file GpuTextureUtils.cpp
 * @brief Implementation of 2D GPU texture upload helpers with exact sRGB-to-linear mip downsampling.
 */
#include "gpu/GpuTextureUtils.hpp"
#include "core/NetworkFetcher.hpp"
#include "gpu/Pipeline.hpp"
#include "scene/TextureDecoder.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <format>

namespace bgl::gpu {

namespace {

const std::array<float, 256>& SrgbToLinearLut() noexcept {
    static const std::array<float, 256> kLut = [] {
        std::array<float, 256> lut{};
        for (size_t i{0}; i < 256; ++i) {
            const float s{static_cast<float>(i) / 255.0f};
            lut[i] = (s <= 0.04045f) ? (s / 12.92f) : std::pow((s + 0.055f) / 1.055f, 2.4f);
        }
        return lut;
    }();
    return kLut;
}

uint8_t LinearToSrgbByte(float lin) noexcept {
    const float c{std::clamp(lin, 0.0f, 1.0f)};
    const float s{(c <= 0.0031308f) ? (c * 12.92f) : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f)};
    return static_cast<uint8_t>(std::clamp(s * 255.0f + 0.5f, 0.0f, 255.0f));
}

std::string LowerExt(std::string_view path) {
    const size_t dot{path.find_last_of('.')};
    if (dot == std::string_view::npos) {
        return {};
    }
    std::string ext{path.substr(dot)};
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

core::Result<scene::DecodedImage> DecodeByHint(std::span<const uint8_t> bytes, std::string_view hint) {
    if (bytes.empty()) {
        return std::unexpected("Image buffer is empty");
    }
    const std::string ext{LowerExt(hint)};
    if (ext == ".jpg" || ext == ".jpeg") {
        return scene::TextureDecoder::DecodeJPEG(bytes);
    }
    if (ext == ".webp") {
        return scene::TextureDecoder::DecodeWebP(bytes);
    }
    if (ext == ".png") {
        return scene::TextureDecoder::DecodePNG(bytes);
    }
    // Sniff magic bytes when no extension hint is provided
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4E && bytes[3] == 0x47) {
        return scene::TextureDecoder::DecodePNG(bytes);
    }
    if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF) {
        return scene::TextureDecoder::DecodeJPEG(bytes);
    }
    if (bytes.size() >= 12 && bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == 'F' &&
        bytes[8] == 'W' && bytes[9] == 'E' && bytes[10] == 'B' && bytes[11] == 'P') {
        return scene::TextureDecoder::DecodeWebP(bytes);
    }
    return scene::TextureDecoder::DecodePNG(bytes);
}

} // namespace

std::vector<uint8_t> DownsampleRgba8MipLevel(std::span<const uint8_t> src, uint32_t srcW, uint32_t srcH, uint32_t dstW,
                                             uint32_t dstH, bool srgb) {
    std::vector<uint8_t> dst(static_cast<size_t>(dstW) * dstH * 4u);
    if (src.empty() || srcW == 0u || srcH == 0u || dstW == 0u || dstH == 0u ||
        src.size() < static_cast<size_t>(srcW) * srcH * 4u) {
        return dst;
    }

    if (!srgb) {
        return PipelineManager::GenerateNextMipLevel(src, srcW, srcH, dstW, dstH, false);
    }

    const auto& lut{SrgbToLinearLut()};
    for (uint32_t y{0}; y < dstH; ++y) {
        for (uint32_t x{0}; x < dstW; ++x) {
            const uint32_t x0{std::min(x * 2u, srcW - 1u)};
            const uint32_t x1{std::min(x * 2u + 1u, srcW - 1u)};
            const uint32_t y0{std::min(y * 2u, srcH - 1u)};
            const uint32_t y1{std::min(y * 2u + 1u, srcH - 1u)};

            const size_t i00{(static_cast<size_t>(y0) * srcW + x0) * 4u};
            const size_t i10{(static_cast<size_t>(y0) * srcW + x1) * 4u};
            const size_t i01{(static_cast<size_t>(y1) * srcW + x0) * 4u};
            const size_t i11{(static_cast<size_t>(y1) * srcW + x1) * 4u};
            const size_t dstIdx{(static_cast<size_t>(y) * dstW + x) * 4u};

            for (size_t c{0}; c < 3u; ++c) {
                const float avgLin{(lut[src[i00 + c]] + lut[src[i10 + c]] + lut[src[i01 + c]] + lut[src[i11 + c]]) *
                                   0.25f};
                dst[dstIdx + c] = LinearToSrgbByte(avgLin);
            }
            const uint32_t sumA{static_cast<uint32_t>(src[i00 + 3u]) + src[i10 + 3u] + src[i01 + 3u] + src[i11 + 3u]};
            dst[dstIdx + 3u] = static_cast<uint8_t>((sumA + 2u) / 4u);
        }
    }
    return dst;
}

core::Result<LoadedTexture2D> LoadTexture2DFromMemory(rhi::Device* device, std::span<const uint8_t> encodedBytes,
                                                      std::string_view formatHint, const Texture2DLoadOptions& opts) {
    if (!device || !device->IsValid()) {
        return std::unexpected("LoadTexture2DFromMemory requires a valid rhi::Device");
    }
    auto decoded{DecodeByHint(encodedBytes, formatHint)};
    if (!decoded) {
        return std::unexpected(std::format("Failed to decode texture '{}': {}", opts.label, decoded.error()));
    }
    if (decoded->width == 0u || decoded->height == 0u || decoded->rgbaData.empty()) {
        return std::unexpected(std::format("Decoded texture '{}' is empty", opts.label));
    }

    const uint32_t mipLevels =
        opts.generateMips ? PipelineManager::CalculateMipLevels(decoded->width, decoded->height) : 1u;
    const rhi::Format fmt = opts.srgb ? rhi::Format::RGBA8UnormSrgb : rhi::Format::RGBA8Unorm;

    auto texRes{device->CreateTexture({
        .label = opts.label,
        .size = {decoded->width, decoded->height, 1u},
        .mipLevelCount = mipLevels,
        .format = fmt,
        .usage = rhi::TextureUsage::TextureBinding | rhi::TextureUsage::CopyDst,
    })};
    if (!texRes) {
        return std::unexpected(texRes.error());
    }

    device->WriteTexture({.texture = texRes->Get(), .mipLevel = 0u},
                         std::as_bytes(std::span<const uint8_t>{decoded->rgbaData}),
                         {.offset = 0u, .bytesPerRow = decoded->width * 4u, .rowsPerImage = decoded->height},
                         {decoded->width, decoded->height, 1u});

    if (mipLevels > 1u) {
        std::vector<uint8_t> prevMip{std::move(decoded->rgbaData)};
        uint32_t prevW{decoded->width};
        uint32_t prevH{decoded->height};
        for (uint32_t m{1u}; m < mipLevels; ++m) {
            const uint32_t dstW{std::max(1u, prevW / 2u)};
            const uint32_t dstH{std::max(1u, prevH / 2u)};
            std::vector<uint8_t> nextMip{DownsampleRgba8MipLevel(prevMip, prevW, prevH, dstW, dstH, opts.srgb)};
            device->WriteTexture({.texture = texRes->Get(), .mipLevel = m},
                                 std::as_bytes(std::span<const uint8_t>{nextMip}),
                                 {.offset = 0u, .bytesPerRow = dstW * 4u, .rowsPerImage = dstH}, {dstW, dstH, 1u});
            prevMip = std::move(nextMip);
            prevW = dstW;
            prevH = dstH;
        }
    }

    auto viewRes{device->CreateTextureView(texRes->Get(), {.label = opts.label})};
    if (!viewRes) {
        return std::unexpected(viewRes.error());
    }

    auto samplerRes{device->CreateSampler({
        .label = opts.label,
        .addressModeU = opts.addressMode,
        .addressModeV = opts.addressMode,
        .addressModeW = opts.addressMode,
        .magFilter = rhi::FilterMode::Linear,
        .minFilter = rhi::FilterMode::Linear,
        .mipmapFilter = rhi::FilterMode::Linear,
        .maxAnisotropy = opts.maxAnisotropy,
    })};
    if (!samplerRes) {
        return std::unexpected(samplerRes.error());
    }

    return LoadedTexture2D{
        .texture = std::move(*texRes),
        .view = std::move(*viewRes),
        .sampler = std::move(*samplerRes),
        .width = decoded->width,
        .height = decoded->height,
        .mipLevels = mipLevels,
    };
}

core::Result<LoadedTexture2D> LoadTexture2DFromUri(rhi::Device* device, std::string_view uriOrPath,
                                                   const Texture2DLoadOptions& opts) {
    auto bytes{core::NetworkFetcher::FetchSync(uriOrPath)};
    if (!bytes) {
        return std::unexpected(std::format("Failed to fetch texture '{}': {}", uriOrPath, bytes.error()));
    }
    return LoadTexture2DFromMemory(device, *bytes, uriOrPath, opts);
}

} // namespace bgl::gpu

