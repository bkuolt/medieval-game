/**
 * @file TerrainPass.cpp
 * @brief Implementation of 4x4 chunked terrain rendering and dynamic splatmap GPU uploads.
 */
#include "render/TerrainPass.hpp"
#include "core/Log.hpp"
#include "core/NetworkFetcher.hpp"
#include "gpu/Context.hpp"
#include "gpu/Pipeline.hpp"
#include "gpu/PipelineBuilder.hpp"
#include "gpu/ShaderManager.hpp"
#include "render/PrefabRegistry.hpp"
#include "scene/TextureDecoder.hpp"
#include <array>
#include <format>

namespace medieval::render {

TerrainPass::~TerrainPass() {
    Shutdown();
}

bgl::core::Result<TerrainPass::LayerTexture> TerrainPass::LoadPngTexture(const char* relativePath, const char* label) {
bgl::core::Result<bgl::gpu::LoadedTexture2D> TerrainPass::LoadPngTexture(const char* relativePath,
                                                                         const char* label) {
    const std::string path{ResolveAssetPath(relativePath)};
    auto bytes{bgl::core::NetworkFetcher::FetchSync(path)};
    if (!bytes) {
        return std::unexpected(std::format("TerrainPass failed to read '{}': {}", path, bytes.error()));
    }
    auto decoded{bgl::scene::TextureDecoder::DecodePNG(*bytes)};
    if (!decoded) {
        return std::unexpected(std::format("TerrainPass failed to decode '{}': {}", path, decoded.error()));
    }

    const uint32_t mipLevels{bgl::gpu::PipelineManager::CalculateMipLevels(decoded->width, decoded->height)};
    auto texRes{device_->CreateTexture({
        .label = label,
        .size = {decoded->width, decoded->height, 1u},
        .mipLevelCount = mipLevels,
        .format = bgl::rhi::Format::RGBA8UnormSrgb,
        .usage = bgl::rhi::TextureUsage::TextureBinding | bgl::rhi::TextureUsage::CopyDst,
    })};
    if (!texRes) {
        return std::unexpected(texRes.error());
    }

    device_->WriteTexture({.texture = texRes->Get(), .mipLevel = 0},
                          std::as_bytes(std::span<const uint8_t>{decoded->rgbaData}),
                          {.offset = 0, .bytesPerRow = decoded->width * 4u, .rowsPerImage = decoded->height},
                          {decoded->width, decoded->height, 1u});

    if (mipLevels > 1u) {
        std::vector<uint8_t> prevMip{decoded->rgbaData};
        uint32_t prevW{decoded->width};
        uint32_t prevH{decoded->height};
        for (uint32_t m{1}; m < mipLevels; ++m) {
            const uint32_t dstW{std::max(1u, prevW / 2u)};
            const uint32_t dstH{std::max(1u, prevH / 2u)};
            std::vector<uint8_t> nextMip{
                bgl::gpu::PipelineManager::GenerateNextMipLevel(prevMip, prevW, prevH, dstW, dstH, false)};
            device_->WriteTexture({.texture = texRes->Get(), .mipLevel = m},
                                  std::as_bytes(std::span<const uint8_t>{nextMip}),
                                  {.offset = 0, .bytesPerRow = dstW * 4u, .rowsPerImage = dstH}, {dstW, dstH, 1u});
            prevMip = std::move(nextMip);
            prevW = dstW;
            prevH = dstH;
        }
    }

    auto viewRes{device_->CreateTextureView(texRes->Get(), {.label = label})};
    if (!viewRes) {
        return std::unexpected(viewRes.error());
    }

    LayerTexture out{};
    out.texture = std::move(*texRes);
    out.view = std::move(*viewRes);
    return out;
    return bgl::gpu::LoadTexture2DFromUri(device_, path,
                                          bgl::gpu::Texture2DLoadOptions{
                                              .label = label,
                                              .srgb = true,
                                              .generateMips = true,
                                              .addressMode = bgl::rhi::AddressMode::Repeat,
                                              .maxAnisotropy = 8,
                                          });
}

void TerrainPass::BuildChunkMeshes(const sim::TerrainWorld& terrain, uint16_t dirtyMask) {
    constexpr int kQuads{sim::TerrainWorld::kChunkQuads};
    constexpr int kVertsPerEdge{kQuads + 1};
    constexpr size_t kTotalChunks{static_cast<size_t>(sim::TerrainWorld::kChunksPerAxis) *
                                  sim::TerrainWorld::kChunksPerAxis};

    if (!sharedIndexBuffer_) {
        std::vector<uint32_t> sharedIndices{};
        sharedIndices.reserve(static_cast<size_t>(kQuads) * kQuads * 6u);
        for (int z{0}; z < kQuads; ++z) {
            for (int x{0}; x < kQuads; ++x) {
                const uint32_t i00{static_cast<uint32_t>(z * kVertsPerEdge + x)};
                const uint32_t i10{i00 + 1u};
                const uint32_t i01{i00 + static_cast<uint32_t>(kVertsPerEdge)};
                const uint32_t i11{i01 + 1u};
                sharedIndices.push_back(i00);
                sharedIndices.push_back(i01);
                sharedIndices.push_back(i10);
                sharedIndices.push_back(i10);
                sharedIndices.push_back(i01);
                sharedIndices.push_back(i11);
            }
        }
        sharedIndexCount_ = static_cast<uint32_t>(sharedIndices.size());
        auto ib{device_->CreateBuffer({
            .label = "TerrainSharedIB",
            .size = sharedIndices.size() * sizeof(uint32_t),
            .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
        })};
        if (ib) {
            sharedIndexBuffer_ = std::move(*ib);
            device_->WriteBuffer(sharedIndexBuffer_.Get(), std::span<const uint32_t>{sharedIndices});
        }
    }

    if (chunks_.size() != kTotalChunks) {
        chunks_.resize(kTotalChunks);
        dirtyMask = 0xFFFFu;
    }

    std::vector<bgl::core::Vertex> verts{};
    verts.reserve(static_cast<size_t>(kVertsPerEdge) * kVertsPerEdge);

    for (int cz{0}; cz < sim::TerrainWorld::kChunksPerAxis; ++cz) {
        for (int cx{0}; cx < sim::TerrainWorld::kChunksPerAxis; ++cx) {
            const size_t cIdx{static_cast<size_t>(cz * sim::TerrainWorld::kChunksPerAxis + cx)};
            if ((dirtyMask & static_cast<uint16_t>(1u << cIdx)) == 0u) {
                continue;
            }
            verts.clear();
            const int baseX{cx * kQuads - sim::TerrainWorld::kHalfSizeMeters};
            const int baseZ{cz * kQuads - sim::TerrainWorld::kHalfSizeMeters};

            for (int lz{0}; lz <= kQuads; ++lz) {
                for (int lx{0}; lx <= kQuads; ++lx) {
                    const float wx{static_cast<float>(baseX + lx)};
                    const float wz{static_cast<float>(baseZ + lz)};
                    const float wy{terrain.HeightAt(wx, wz)};
                    const glm::vec3 n{terrain.NormalAt(wx, wz)};
                    const float u{(wx + static_cast<float>(sim::TerrainWorld::kHalfSizeMeters)) /
                                  static_cast<float>(sim::TerrainWorld::kWorldSizeMeters)};
                    const float v{(wz + static_cast<float>(sim::TerrainWorld::kHalfSizeMeters)) /
                                  static_cast<float>(sim::TerrainWorld::kWorldSizeMeters)};

                    bgl::core::Vertex vert{};
                    vert.position = {wx, wy, wz};
                    vert.normal = n;
                    vert.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
                    vert.uv = {u, v};
                    verts.push_back(vert);
                }
            }

            ChunkMesh& chunk{chunks_[cIdx]};
            chunk.bounds = terrain.GetChunkBounds(cx, cz);
            if (!chunk.vertexBuffer) {
                auto vb{device_->CreateBuffer({
                    .label = "TerrainChunkVB",
                    .size = verts.size() * sizeof(bgl::core::Vertex),
                    .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
                })};
                if (vb) {
                    chunk.vertexBuffer = std::move(*vb);
                }
            }
            if (chunk.vertexBuffer) {
                device_->WriteBuffer(chunk.vertexBuffer.Get(), std::span<const bgl::core::Vertex>{verts});
            }
        }
    }
}

bgl::core::Result<void> TerrainPass::Initialize(bgl::rhi::Device* device,
                                                bgl::rhi::BindGroupLayoutHandle sceneGlobalsBgl, uint32_t sampleCount,
                                                const sim::TerrainWorld& terrain) {
    Shutdown();
    if (!device || !device->IsValid() || !sceneGlobalsBgl) {
        return std::unexpected("TerrainPass requires a valid RHI device and sceneGlobalsBgl");
    }
    device_ = device;

    auto shaderRes{bgl::gpu::ShaderManager::Instance().LoadAndCompile(device_, "terrain.wgsl", "TerrainShader")};
    if (!shaderRes) {
        return std::unexpected(std::format("TerrainPass shader failed: {}", shaderRes.error()));
    }
    shader_ = std::move(*shaderRes);

    const std::array<bgl::rhi::BindGroupLayoutEntry, 8> bglEntries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::VertexFragment, false,
                                                      sizeof(TerrainUniforms)),
        bgl::rhi::BindGroupLayoutEntry::Texture(1, bgl::rhi::ShaderStage::Fragment),
        bgl::rhi::BindGroupLayoutEntry::Texture(2, bgl::rhi::ShaderStage::Fragment),
        bgl::rhi::BindGroupLayoutEntry::Texture(3, bgl::rhi::ShaderStage::Fragment),
        bgl::rhi::BindGroupLayoutEntry::Texture(4, bgl::rhi::ShaderStage::Fragment),
        bgl::rhi::BindGroupLayoutEntry::Texture(5, bgl::rhi::ShaderStage::Fragment),
        bgl::rhi::BindGroupLayoutEntry::Sampler(6, bgl::rhi::ShaderStage::Fragment),
        bgl::rhi::BindGroupLayoutEntry::Texture(7, bgl::rhi::ShaderStage::Fragment),
    }};
    auto bglRes{device_->CreateBindGroupLayout({.label = "TerrainGroup1Bgl", .entries = bglEntries})};
    if (!bglRes) {
        return std::unexpected(bglRes.error());
    }
    group1Bgl_ = std::move(*bglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 2> layouts{sceneGlobalsBgl, group1Bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "TerrainPipelineLayout", .bindGroupLayouts = layouts})};
    if (!plRes) {
        return std::unexpected(plRes.error());
    auto built{bgl::gpu::GraphicsPipelineBuilder{}
                   .SetLabel("TerrainPipeline")
                   .SetShader(shader_.Get(), "vs_terrain", "fs_terrain")
                   .AddBindGroupLayout(sceneGlobalsBgl)
                   .AddBindGroupLayout(group1Bgl_.Get())
                   .UseCoreVertexLayout()
                   .SetColorFormat(bgl::gpu::Context::GetHdrFormat())
                   .SetDepthFormat(bgl::gpu::Context::GetDepthFormat())
                   .SetDepthWrite(true)
                   .SetDepthCompare(bgl::rhi::CompareOp::Less)
                   .SetCullMode(bgl::rhi::CullMode::Back)
                   .SetSampleCount(sampleCount)
                   .Build(device_)};
    if (!built) {
        return std::unexpected(built.error());
    }
    pipelineLayout_ = std::move(*plRes);
    pipelineLayout_ = std::move(built->layout);
    pipeline_ = std::move(built->pipeline);

    const std::array<bgl::rhi::VertexAttribute, 4> attrs{{
        {bgl::rhi::VertexFormat::Float32x3, offsetof(bgl::core::Vertex, position), 0},
        {bgl::rhi::VertexFormat::Float32x3, offsetof(bgl::core::Vertex, normal), 1},
        {bgl::rhi::VertexFormat::Float32x4, offsetof(bgl::core::Vertex, tangent), 2},
        {bgl::rhi::VertexFormat::Float32x2, offsetof(bgl::core::Vertex, uv), 3},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(bgl::core::Vertex),
            .stepMode = bgl::rhi::VertexStepMode::Vertex,
            .attributes = attrs,
        },
    }};
    const std::array<bgl::rhi::ColorTargetState, 1> colorTargets{{
        {
            .format = bgl::gpu::Context::GetHdrFormat(),
            .blend = std::nullopt,
            .writeMask = bgl::rhi::ColorWriteMask::All,
        },
    }};
    const bgl::rhi::DepthStencilState depthState{
        .format = bgl::rhi::Format::Depth32Float,
        .depthWriteEnabled = true,
        .depthCompare = bgl::rhi::CompareOp::Less,
    };

    auto pipeRes{device_->CreateRenderPipeline({
        .label = "TerrainPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_terrain",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_terrain",
        .colorTargets = colorTargets,
        .depthStencil = depthState,
        .topology = bgl::rhi::Topology::TriangleList,
        .cullMode = bgl::rhi::CullMode::Back,
        .sampleCount = std::max(1u, sampleCount),
    })};
    if (!pipeRes) {
        return std::unexpected(pipeRes.error());
    }
    pipeline_ = std::move(*pipeRes);

    auto uboRes{device_->CreateBuffer({
        .label = "TerrainUniforms",
        .size = sizeof(TerrainUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    auto sampRes{device_->CreateSampler({
        .label = "TerrainSampler",
        .addressModeU = bgl::rhi::AddressMode::Repeat,
        .addressModeV = bgl::rhi::AddressMode::Repeat,
        .magFilter = bgl::rhi::FilterMode::Linear,
        .minFilter = bgl::rhi::FilterMode::Linear,
        .mipmapFilter = bgl::rhi::FilterMode::Linear,
        .maxAnisotropy = 8,
    })};
    if (!sampRes) {
        return std::unexpected(sampRes.error());
    }
    sampler_ = std::move(*sampRes);

    auto splatRaw{device_->CreateTexture({
        .label = "TerrainSplatmapHiRes",
        .size = {sim::TerrainWorld::kHiResSplatDim, sim::TerrainWorld::kHiResSplatDim, 1u},
        .format = bgl::rhi::Format::RGBA8Unorm,
        .usage = bgl::rhi::TextureUsage::TextureBinding | bgl::rhi::TextureUsage::CopyDst,
    })};
    if (!splatRaw) {
        return std::unexpected(splatRaw.error());
    }
    auto splatView{device_->CreateTextureView(splatRaw->Get(), {.label = "TerrainSplatmapView"})};
    if (!splatView) {
        return std::unexpected(splatView.error());
    }
    splatTex_.texture = std::move(*splatRaw);
    splatTex_.view = std::move(*splatView);
    splatTex_ = std::move(*splatRaw);
    splatView_ = std::move(*splatView);

    auto aoRaw{device_->CreateTexture({
        .label = "TerrainContactAo",
        .size = {sim::TerrainWorld::kHiResSplatDim, sim::TerrainWorld::kHiResSplatDim, 1u},
        .format = bgl::rhi::Format::R8Unorm,
        .usage = bgl::rhi::TextureUsage::TextureBinding | bgl::rhi::TextureUsage::CopyDst,
    })};
    if (!aoRaw) {
        return std::unexpected(aoRaw.error());
    }
    auto aoView{device_->CreateTextureView(aoRaw->Get(), {.label = "TerrainContactAoView"})};
    if (!aoView) {
        return std::unexpected(aoView.error());
    }
    aoTex_.texture = std::move(*aoRaw);
    aoTex_.view = std::move(*aoView);
    aoTex_ = std::move(*aoRaw);
    aoView_ = std::move(*aoView);

    auto g{LoadPngTexture("games/medieval/assets/textures/terrain_grass.png", "TerrainGrass")};
    auto d{LoadPngTexture("games/medieval/assets/textures/terrain_dirt.png", "TerrainDirt")};
    auto c{LoadPngTexture("games/medieval/assets/textures/terrain_cobble.png", "TerrainCobble")};
    auto r{LoadPngTexture("games/medieval/assets/textures/terrain_rock.png", "TerrainRock")};
    if (!g)
        return std::unexpected(g.error());
    if (!d)
        return std::unexpected(d.error());
    if (!c)
        return std::unexpected(c.error());
    if (!r)
        return std::unexpected(r.error());
    grassTex_ = std::move(*g);
    dirtTex_ = std::move(*d);
    cobbleTex_ = std::move(*c);
    rockTex_ = std::move(*r);

    const std::array<bgl::rhi::BindGroupEntry, 8> bgEntries{{
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(TerrainUniforms)),
        bgl::rhi::BindGroupEntry::TextureView(1, splatTex_.view.Get()),
        bgl::rhi::BindGroupEntry::TextureView(1, splatView_.Get()),
        bgl::rhi::BindGroupEntry::TextureView(2, grassTex_.view.Get()),
        bgl::rhi::BindGroupEntry::TextureView(3, dirtTex_.view.Get()),
        bgl::rhi::BindGroupEntry::TextureView(4, cobbleTex_.view.Get()),
        bgl::rhi::BindGroupEntry::TextureView(5, rockTex_.view.Get()),
        bgl::rhi::BindGroupEntry::Sampler(6, sampler_.Get()),
        bgl::rhi::BindGroupEntry::TextureView(7, aoTex_.view.Get()),
        bgl::rhi::BindGroupEntry::TextureView(7, aoView_.Get()),
    }};
    auto bgRes{
        device_->CreateBindGroup({.label = "TerrainGroup1Bg", .layout = group1Bgl_.Get(), .entries = bgEntries})};
    if (!bgRes) {
        return std::unexpected(bgRes.error());
    }
    group1Bg_ = std::move(*bgRes);

    BuildChunkMeshes(terrain, 0xFFFFu);
    BGL_LOG_INFO("TerrainPass initialized ({} chunks, {}x{} hi-res splat + contact AO).", chunks_.size(),
                 sim::TerrainWorld::kHiResSplatDim, sim::TerrainWorld::kHiResSplatDim);
    return {};
}

void TerrainPass::Render(bgl::rhi::RenderPassEncoder& pass, const bgl::gpu::FrameView& frameView,
                         bgl::rhi::BindGroupHandle sceneGlobalsBg, sim::TerrainWorld& terrain,
                         const glm::mat4& lightViewProj, const glm::vec3& sunDir, float rainWetness, float timeSec) {
    if (!pipeline_ || !sceneGlobalsBg || chunks_.empty()) {
        return;
    }

    if (terrain.IsHeightDirty()) {
        BuildChunkMeshes(terrain, terrain.DirtyChunkMask());
        terrain.ClearHeightDirty();
    }

    if (terrain.IsSplatmapDirty()) {
        device_->WriteTexture({.texture = splatTex_.texture.Get(), .mipLevel = 0},
        device_->WriteTexture({.texture = splatTex_.Get(), .mipLevel = 0},
                              std::as_bytes(terrain.HiResSplatmapRgba()),
                              {.offset = 0,
                               .bytesPerRow = sim::TerrainWorld::kHiResSplatDim * 4u,
                               .rowsPerImage = sim::TerrainWorld::kHiResSplatDim},
                              {sim::TerrainWorld::kHiResSplatDim, sim::TerrainWorld::kHiResSplatDim, 1u});
        terrain.ClearSplatmapDirty();
    }
    if (terrain.IsAoDirty()) {
        device_->WriteTexture({.texture = aoTex_.texture.Get(), .mipLevel = 0}, std::as_bytes(terrain.ContactAoR8()),
        device_->WriteTexture({.texture = aoTex_.Get(), .mipLevel = 0}, std::as_bytes(terrain.ContactAoR8()),
                              {.offset = 0,
                               .bytesPerRow = sim::TerrainWorld::kHiResSplatDim,
                               .rowsPerImage = sim::TerrainWorld::kHiResSplatDim},
                              {sim::TerrainWorld::kHiResSplatDim, sim::TerrainWorld::kHiResSplatDim, 1u});
        terrain.ClearAoDirty();
    }

    const TerrainUniforms ubo{
        .viewProj = frameView.viewProj,
        .lightViewProj = lightViewProj,
        .sunDirRain = {sunDir.x, sunDir.y, sunDir.z, rainWetness},
        .params = {static_cast<float>(sim::TerrainWorld::kWorldSizeMeters), 0.25f, timeSec, 0.0f},
        .camPos = {frameView.cameraPos.x, frameView.cameraPos.y, frameView.cameraPos.z, 1.0f},
    };
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    const bgl::core::Frustum frustum{bgl::core::Frustum::FromViewProjection(frameView.viewProj)};
    pass.SetPipeline(pipeline_.Get());
    pass.SetBindGroup(0, sceneGlobalsBg);
    pass.SetBindGroup(1, group1Bg_.Get());

    if (!sharedIndexBuffer_ || sharedIndexCount_ == 0u) {
        return;
    }
    pass.SetIndexBuffer(sharedIndexBuffer_.Get(), bgl::rhi::IndexFormat::Uint32);
    for (const auto& chunk : chunks_) {
        if (!chunk.vertexBuffer || !frustum.IntersectsAABB(chunk.bounds)) {
            continue;
        }
        pass.SetVertexBuffer(0, chunk.vertexBuffer.Get());
        pass.DrawIndexed(sharedIndexCount_);
    }
}

void TerrainPass::Shutdown() noexcept {
    chunks_.clear();
    sharedIndexBuffer_.Reset();
    sharedIndexCount_ = 0;
    group1Bg_.Reset();
    aoTex_ = {};
    splatTex_ = {};
    aoView_.Reset();
    aoTex_.Reset();
    splatView_.Reset();
    splatTex_.Reset();
    grassTex_ = {};
    dirtTex_ = {};
    cobbleTex_ = {};
    rockTex_ = {};
    sampler_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    group1Bgl_.Reset();
    shader_.Reset();
    device_ = nullptr;
}

} // namespace medieval::render
