/**
 * @file MinimapPass.cpp
 * @brief GPU-rotated circular minimap with track loop, context roads, and player arrow.
 */
#include "render/MinimapPass.hpp"
#include "render/ShaderLoader.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <span>
#include <vector>

namespace racer::render {

namespace {

void AppendRibbon(std::vector<MinimapVertex>& verts, std::vector<uint32_t>& indices, const std::vector<glm::vec2>& pts,
                  float halfWidthM, const glm::vec4& color, float mode, bool closed) {
    if (pts.size() < 2) {
        return;
    }
    const size_t n{pts.size()};
    const size_t segCount{closed ? n : (n - 1)};
    for (size_t i{0}; i < segCount; ++i) {
        const glm::vec2 p0{pts[i]};
        const glm::vec2 p1{pts[(i + 1) % n]};
        const glm::vec2 dir{p1 - p0};
        const float len{glm::length(dir)};
        if (len < 1e-4f) {
            continue;
        }
        const glm::vec2 t{dir / len};
        const glm::vec2 perp{-t.y, t.x};
        const uint32_t base{static_cast<uint32_t>(verts.size())};
        verts.push_back({p0 - perp * halfWidthM, color, mode});
        verts.push_back({p0 + perp * halfWidthM, color, mode});
        verts.push_back({p1 - perp * halfWidthM, color, mode});
        verts.push_back({p1 + perp * halfWidthM, color, mode});
        indices.push_back(base + 0u);
        indices.push_back(base + 1u);
        indices.push_back(base + 2u);
        indices.push_back(base + 1u);
        indices.push_back(base + 3u);
        indices.push_back(base + 2u);
    }
}

} // namespace

MinimapPass::~MinimapPass() {
    Shutdown();
}

bgl::core::Result<void> MinimapPass::Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                                const sim::TrackSpline& track, const sim::TrackDef& trackDef) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("MinimapPass requires a valid RHI device");
    }
    device_ = device;

    auto shRes{LoadRacerShader(device_, "minimap.wgsl", "MinimapShader", true)};
    if (!shRes) {
        return std::unexpected(std::format("MinimapPass shader failed: {}", shRes.error()));
    }
    shader_ = std::move(*shRes);

    const std::array<bgl::rhi::BindGroupLayoutEntry, 1> entries{{
        bgl::rhi::BindGroupLayoutEntry::UniformBuffer(0, bgl::rhi::ShaderStage::VertexFragment, false,
                                                      sizeof(MinimapUniforms)),
    }};
    auto bglRes{device_->CreateBindGroupLayout({.label = "MinimapBgl", .entries = entries})};
    if (!bglRes) {
        return std::unexpected(bglRes.error());
    }
    bgl_ = std::move(*bglRes);

    const std::array<bgl::rhi::BindGroupLayoutHandle, 1> layouts{bgl_.Get()};
    auto plRes{device_->CreatePipelineLayout({.label = "MinimapPipelineLayout", .bindGroupLayouts = layouts})};
    if (!plRes) {
        return std::unexpected(plRes.error());
    }
    pipelineLayout_ = std::move(*plRes);

    const std::array<bgl::rhi::VertexAttribute, 3> attrs{{
        {bgl::rhi::VertexFormat::Float32x2, offsetof(MinimapVertex, pos), 0},
        {bgl::rhi::VertexFormat::Float32x4, offsetof(MinimapVertex, color), 1},
        {bgl::rhi::VertexFormat::Float32, offsetof(MinimapVertex, mode), 2},
    }};
    const std::array<bgl::rhi::VertexBufferLayout, 1> vbLayouts{{
        {
            .arrayStride = sizeof(MinimapVertex),
            .stepMode = bgl::rhi::VertexStepMode::Vertex,
            .attributes = attrs,
        },
    }};
    const std::array<bgl::rhi::ColorTargetState, 1> colorTargets{{
        {
            .format = swapchainFormat,
            .blend = bgl::rhi::BlendState::AlphaBlend(),
            .writeMask = bgl::rhi::ColorWriteMask::All,
        },
    }};

    auto pipeRes{device_->CreateRenderPipeline({
        .label = "MinimapPipeline",
        .layout = pipelineLayout_.Get(),
        .vertexShader = shader_.Get(),
        .vertexEntry = "vs_minimap",
        .vertexBuffers = vbLayouts,
        .fragmentShader = shader_.Get(),
        .fragmentEntry = "fs_minimap",
        .colorTargets = colorTargets,
        .depthStencil = std::nullopt,
        .topology = bgl::rhi::Topology::TriangleList,
        .cullMode = bgl::rhi::CullMode::None,
        .sampleCount = 1u,
    })};
    if (!pipeRes) {
        return std::unexpected(pipeRes.error());
    }
    pipeline_ = std::move(*pipeRes);

    auto uboRes{device_->CreateBuffer({
        .label = "MinimapUniforms",
        .size = sizeof(MinimapUniforms),
        .usage = bgl::rhi::BufferUsage::Uniform | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!uboRes) {
        return std::unexpected(uboRes.error());
    }
    uniformBuffer_ = std::move(*uboRes);

    const std::array<bgl::rhi::BindGroupEntry, 1> bgEntries{{
        bgl::rhi::BindGroupEntry::Buffer(0, uniformBuffer_.Get(), 0, sizeof(MinimapUniforms)),
    }};
    auto bgRes{device_->CreateBindGroup({.label = "MinimapBg", .layout = bgl_.Get(), .entries = bgEntries})};
    if (!bgRes) {
        return std::unexpected(bgRes.error());
    }
    bindGroup_ = std::move(*bgRes);

    // Dynamic buffer for rival/ghost markers (up to 16 quads) + 20 radial 2D speed-lines
    constexpr uint32_t kMaxDynQuads{48u};
    auto dVb{device_->CreateBuffer({
        .label = "MinimapDynVB",
        .size = static_cast<size_t>(kMaxDynQuads) * 4u * sizeof(MinimapVertex),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto dIb{device_->CreateBuffer({
        .label = "MinimapDynIB",
        .size = static_cast<size_t>(kMaxDynQuads) * 6u * sizeof(uint32_t),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (dVb && dIb) {
        dynVb_ = std::move(*dVb);
        dynIb_ = std::move(*dIb);
        std::vector<uint32_t> dIdx{};
        dIdx.reserve(kMaxDynQuads * 6u);
        for (uint32_t q{0}; q < kMaxDynQuads; ++q) {
            const uint32_t b{q * 4u};
            dIdx.insert(dIdx.end(), {b, b + 1u, b + 2u, b + 1u, b + 3u, b + 2u});
        }
        device_->WriteBuffer(dynIb_.Get(), std::span<const uint32_t>{dIdx});
    }

    return RebuildGeometry(track, trackDef);
}

bgl::core::Result<void> MinimapPass::RebuildGeometry(const sim::TrackSpline& track, const sim::TrackDef& trackDef) {
    vb_.Reset();
    ib_.Reset();
    indexCount_ = 0;
    if (!device_ || !device_->IsValid() || !track.IsBuilt()) {
        return {};
    }

    std::vector<MinimapVertex> verts{};
    std::vector<uint32_t> indices{};

    // 1. Background circle quad (mode = 0)
    const glm::vec4 bgCol{0.50f, 0.60f, 0.68f, 0.58f};
    const uint32_t bgBase{static_cast<uint32_t>(verts.size())};
    verts.push_back({{-1.05f, -1.05f}, bgCol, 0.0f});
    verts.push_back({{1.05f, -1.05f}, bgCol, 0.0f});
    verts.push_back({{-1.05f, 1.05f}, bgCol, 0.0f});
    verts.push_back({{1.05f, 1.05f}, bgCol, 0.0f});
    indices.insert(indices.end(), {bgBase, bgBase + 1u, bgBase + 2u, bgBase + 1u, bgBase + 3u, bgBase + 2u});

    // 2. Context roads (mode = 1)
    for (const auto& road : trackDef.minimapContextRoads) {
        AppendRibbon(verts, indices, road, 5.5f, {0.32f, 0.39f, 0.46f, 0.72f}, 1.0f, false);
        AppendRibbon(verts, indices, road, 3.0f, {0.72f, 0.78f, 0.84f, 0.65f}, 1.0f, false);
    }

    // 3. Main track loop (mode = 2): dark outer outline + bright white inner road
    constexpr int kSamples{240};
    std::vector<glm::vec2> trackPts{};
    trackPts.reserve(kSamples);
    const float totalLen{track.GetTotalLength()};
    for (int i{0}; i < kSamples; ++i) {
        const float s{(static_cast<float>(i) / static_cast<float>(kSamples)) * totalLen};
        const sim::TrackSample smp{track.EvaluateAtS(s)};
        trackPts.emplace_back(smp.pos.x, smp.pos.z);
    }
    AppendRibbon(verts, indices, trackPts, 11.5f, {0.16f, 0.22f, 0.28f, 0.92f}, 2.0f, true);
    AppendRibbon(verts, indices, trackPts, 7.2f, {0.97f, 0.98f, 1.00f, 0.98f}, 2.0f, true);

    // 3b. Boost-pad cyan markers along the track loop (mode = 2)
    for (const auto& pad : trackDef.boostPads) {
        const float sMid{0.5f * (pad.sStart + pad.sEnd)};
        const sim::TrackSample smp{track.EvaluateAtS(sMid)};
        const glm::vec2 p{smp.pos.x + smp.right.x * pad.dCenter, smp.pos.z + smp.right.z * pad.dCenter};
        const float r{7.5f};
        const uint32_t b{static_cast<uint32_t>(verts.size())};
        const glm::vec4 cyan{0.10f, 0.94f, 1.0f, 0.95f};
        verts.push_back({{p.x, p.y - r}, cyan, 2.0f});
        verts.push_back({{p.x + r, p.y}, cyan, 2.0f});
        verts.push_back({{p.x, p.y + r}, cyan, 2.0f});
        verts.push_back({{p.x - r, p.y}, cyan, 2.0f});
        indices.insert(indices.end(), {b, b + 1u, b + 2u, b, b + 2u, b + 3u});
    }

    // 3c. Sector split lines S1/S2 in amber (Beta-16)
    for (const float frac : trackDef.sectors) {
        const sim::TrackSample smp{track.EvaluateAtS(frac * totalLen)};
        const glm::vec2 c{smp.pos.x, smp.pos.z};
        const glm::vec2 rn{smp.right.x, smp.right.z};
        const glm::vec2 tn{smp.tangent.x, smp.tangent.z};
        const float hw{12.5f};
        const float hl{3.5f};
        const uint32_t b{static_cast<uint32_t>(verts.size())};
        const glm::vec4 amber{1.0f, 0.72f, 0.16f, 0.95f};
        verts.push_back({c - rn * hw - tn * hl, amber, 2.0f});
        verts.push_back({c + rn * hw - tn * hl, amber, 2.0f});
        verts.push_back({c - rn * hw + tn * hl, amber, 2.0f});
        verts.push_back({c + rn * hw + tn * hl, amber, 2.0f});
        indices.insert(indices.end(), {b, b + 1u, b + 2u, b + 1u, b + 3u, b + 2u});
    }

    // 4. Centered player arrow (mode = 3): dark outline + bright white chevron pointing UP (-Y)
    auto addArrow = [&](float scale, const glm::vec4& col) {
        const uint32_t b{static_cast<uint32_t>(verts.size())};
        verts.push_back({{0.0f, -0.19f * scale}, col, 3.0f});
        verts.push_back({{-0.13f * scale, 0.14f * scale}, col, 3.0f});
        verts.push_back({{0.0f, 0.05f * scale}, col, 3.0f});
        verts.push_back({{0.13f * scale, 0.14f * scale}, col, 3.0f});
        indices.insert(indices.end(), {b, b + 1u, b + 2u, b, b + 2u, b + 3u});
    };
    addArrow(1.22f, {0.10f, 0.14f, 0.20f, 0.95f});
    addArrow(1.00f, {0.95f, 0.98f, 1.00f, 1.00f});

    auto vbRes{device_->CreateBuffer({
        .label = "MinimapVB",
        .size = verts.size() * sizeof(MinimapVertex),
        .usage = bgl::rhi::BufferUsage::Vertex | bgl::rhi::BufferUsage::CopyDst,
    })};
    auto ibRes{device_->CreateBuffer({
        .label = "MinimapIB",
        .size = indices.size() * sizeof(uint32_t),
        .usage = bgl::rhi::BufferUsage::Index | bgl::rhi::BufferUsage::CopyDst,
    })};
    if (!vbRes || !ibRes) {
        return std::unexpected("Failed to allocate Minimap GPU buffers");
    }
    device_->WriteBuffer(vbRes->Get(), std::span<const MinimapVertex>{verts});
    device_->WriteBuffer(ibRes->Get(), std::span<const uint32_t>{indices});
    vb_ = std::move(*vbRes);
    ib_ = std::move(*ibRes);
    indexCount_ = static_cast<uint32_t>(indices.size());
    return {};
}

void MinimapPass::Render(bgl::rhi::RenderPassEncoder& swapchainPass, uint32_t viewportWidth, uint32_t viewportHeight,
                         const sim::ArcadeCarState& car, std::span<const MinimapMarker> markers,
                         float speedLineIntensity, float timeSec) {
    if (!pipeline_ || !bindGroup_ || !vb_ || !ib_ || indexCount_ == 0u || viewportWidth == 0u || viewportHeight == 0u) {
        return;
    }
    const float vpW{static_cast<float>(viewportWidth)};
    const float vpH{static_cast<float>(viewportHeight)};
    const float radiusPx{std::clamp(std::min(vpW, vpH) * 0.125f, 64.0f, 108.0f)};
    const float cx{vpW - radiusPx - 26.0f};
    const float cy{radiusPx + 22.0f};

    const float dynamicRangeM{180.0f + std::clamp(car.speedKmh / 260.0f, 0.0f, 1.0f) * 90.0f};
    const MinimapUniforms ubo{
        .centerRadiusPx = {cx, cy, radiusPx, 0.0f},
        .carPose = {car.worldPos.x, car.worldPos.z, std::sin(car.yawRad), std::cos(car.yawRad)},
        .mapScale = {dynamicRangeM, vpW, vpH, 0.0f},
        .borderColor = {0.96f, 0.98f, 1.0f, 0.96f},
    };
    device_->WriteBufferValue(uniformBuffer_.Get(), ubo);

    swapchainPass.SetPipeline(pipeline_.Get());
    swapchainPass.SetBindGroup(0, bindGroup_.Get());
    swapchainPass.SetVertexBuffer(0, vb_.Get());
    swapchainPass.SetIndexBuffer(ib_.Get(), bgl::rhi::IndexFormat::Uint32);
    swapchainPass.DrawIndexed(indexCount_);

    // Dynamic rival/ghost markers (mode = 4) + 20 radial 2D speed-lines (mode = 5)
    if (dynVb_ && dynIb_ && (!markers.empty() || speedLineIntensity > 0.02f)) {
        std::vector<MinimapVertex> dVerts{};
        dVerts.reserve(48u * 4u);
        uint32_t quadCount{0u};

        for (const auto& m : markers) {
            if (quadCount >= 16u) {
                break;
            }
            const float r{m.radiusM};
            dVerts.push_back({{m.worldXZ.x - r, m.worldXZ.y - r}, m.color, 4.0f});
            dVerts.push_back({{m.worldXZ.x + r, m.worldXZ.y - r}, m.color, 4.0f});
            dVerts.push_back({{m.worldXZ.x - r, m.worldXZ.y + r}, m.color, 4.0f});
            dVerts.push_back({{m.worldXZ.x + r, m.worldXZ.y + r}, m.color, 4.0f});
            ++quadCount;
        }

        if (speedLineIntensity > 0.02f) {
            constexpr int kLines{20};
            for (int i{0}; i < kLines && quadCount < 48u; ++i) {
                const float ang{(static_cast<float>(i) / static_cast<float>(kLines)) * 6.2831853f +
                                std::sin(timeSec * 3.0f + static_cast<float>(i)) * 0.04f};
                const float ca{std::cos(ang)};
                const float sa{std::sin(ang)};
                const float phase{std::fmod(timeSec * 2.8f + static_cast<float>(i) * 0.37f, 1.0f)};
                const float rInner{0.62f + 0.16f * phase};
                const float rOuter{1.42f};
                const float halfW{0.0055f + 0.004f * speedLineIntensity};
                const glm::vec2 p0{ca * rInner, sa * rInner};
                const glm::vec2 p1{ca * rOuter, sa * rOuter};
                const glm::vec2 perp{-sa * halfW, ca * halfW};
                const glm::vec4 cIn{0.85f, 0.96f, 1.0f, 0.0f};
                const glm::vec4 cOut{0.85f, 0.96f, 1.0f, 0.34f * speedLineIntensity};
                dVerts.push_back({p0 - perp * 0.3f, cIn, 5.0f});
                dVerts.push_back({p0 + perp * 0.3f, cIn, 5.0f});
                dVerts.push_back({p1 - perp, cOut, 5.0f});
                dVerts.push_back({p1 + perp, cOut, 5.0f});
                ++quadCount;
            }
        }

        if (quadCount > 0u) {
            device_->WriteBuffer(dynVb_.Get(), std::span<const MinimapVertex>{dVerts});
            swapchainPass.SetVertexBuffer(0, dynVb_.Get());
            swapchainPass.SetIndexBuffer(dynIb_.Get(), bgl::rhi::IndexFormat::Uint32);
            swapchainPass.DrawIndexed(quadCount * 6u);
        }
    }
}

void MinimapPass::Shutdown() noexcept {
    dynIb_.Reset();
    dynVb_.Reset();
    ib_.Reset();
    vb_.Reset();
    indexCount_ = 0;
    bindGroup_.Reset();
    uniformBuffer_.Reset();
    pipeline_.Reset();
    pipelineLayout_.Reset();
    bgl_.Reset();
    shader_.Reset();
    device_ = nullptr;
}

} // namespace racer::render
