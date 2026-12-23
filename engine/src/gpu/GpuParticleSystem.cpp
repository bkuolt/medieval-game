/**
 * @file GpuParticleSystem.cpp
 * @brief GPU compute particle ring-buffer simulation and billboard rendering.
 */
#include "gpu/GpuParticleSystem.hpp"
#include "core/Log.hpp"
#include "core/MemoryTracker.hpp"
#include "gpu/ShaderManager.hpp"
#include <algorithm>
#include <array>

namespace bgl::gpu {

core::Result<void> GpuParticleSystem::Initialize(rhi::Device* device, rhi::Format hdrFormat, uint32_t sampleCount,
                                                 uint32_t maxParticles, bool additiveBlend, bool weatherBox) {
    Shutdown();
    if (!device || !device->IsValid()) {
        return std::unexpected("GpuParticleSystem requires a valid rhi::Device");
    }
    device_ = device;
    maxParticles_ = std::max(64u, maxParticles);
    additiveBlend_ = additiveBlend;
    weatherBox_ = weatherBox;

    const char* simFile{weatherBox_ ? "weather_sim.wgsl" : "particles_sim.wgsl"};
    const char* simEntry{weatherBox_ ? "cs_weather" : "cs_simulate"};
    const uint64_t simUboSize{weatherBox_ ? sizeof(WeatherSimUniforms) : sizeof(SimUniforms)};

    auto simShader{ShaderManager::Instance().LoadAndCompile(device_, simFile, "ParticleSimShader", true)};
    auto rndShader{
        ShaderManager::Instance().LoadAndCompile(device_, "particles_render.wgsl", "ParticleRenderShader", true)};
    if (!simShader || !rndShader) {
        return std::unexpected("GpuParticleSystem shader compilation failed");
    }

    const uint64_t bufSize{static_cast<uint64_t>(maxParticles_) * sizeof(GpuParticle)};
    auto pBuf{device_->CreateBuffer({
        .label = "GpuParticleRingBuffer",
        .size = bufSize,
        .usage = rhi::BufferUsage::Storage | rhi::BufferUsage::CopyDst,
    })};
    auto sUbo{device_->CreateBuffer({
        .label = "GpuParticleSimUBO",
        .size = simUboSize,
        .usage = rhi::BufferUsage::Uniform | rhi::BufferUsage::CopyDst,
    })};
    auto rUbo{device_->CreateBuffer({
        .label = "GpuParticleRenderUBO",
        .size = sizeof(RenderUniforms),
        .usage = rhi::BufferUsage::Uniform | rhi::BufferUsage::CopyDst,
    })};
    if (!pBuf || !sUbo || !rUbo) {
        return std::unexpected("GpuParticleSystem failed to allocate GPU buffers");
    }
    particleBuffer_ = std::move(*pBuf);
    simUniformBuffer_ = std::move(*sUbo);
    renderUniformBuffer_ = std::move(*rUbo);
    core::MemoryTracker::Instance().TrackBufferAlloc(bufSize);

    const std::array<rhi::BindGroupLayoutEntry, 2> simEntries{{
        rhi::BindGroupLayoutEntry::UniformBuffer(0, rhi::ShaderStage::Compute, false, simUboSize),
        rhi::BindGroupLayoutEntry::StorageBuffer(1, rhi::ShaderStage::Compute, false),
    }};
    auto sBgl{device_->CreateBindGroupLayout({.label = "GpuParticleSimBGL", .entries = simEntries})};
    if (!sBgl) return std::unexpected(sBgl.error());
    simBgl_ = std::move(*sBgl);

    const std::array<rhi::BindGroupEntry, 2> sBgEntries{{
        rhi::BindGroupEntry::Buffer(0, simUniformBuffer_.Get(), 0, simUboSize),
        rhi::BindGroupEntry::Buffer(1, particleBuffer_.Get(), 0, bufSize),
    }};
    auto sBg{device_->CreateBindGroup({.label = "GpuParticleSimBG", .layout = simBgl_.Get(), .entries = sBgEntries})};
    if (!sBg) return std::unexpected(sBg.error());
    simBg_ = std::move(*sBg);

    const std::array<rhi::BindGroupLayoutHandle, 1> sLayouts{simBgl_.Get()};
    auto sPl{device_->CreatePipelineLayout({.label = "GpuParticleSimPL", .bindGroupLayouts = sLayouts})};
    if (!sPl) return std::unexpected(sPl.error());

    auto sPipe{device_->CreateComputePipeline({
        .label = "GpuParticleSimPipeline",
        .layout = sPl->Get(),
        .shader = simShader->Get(),
        .entryPoint = simEntry,
    })};
    if (!sPipe) return std::unexpected(sPipe.error());
    simPipeline_ = std::move(*sPipe);

    // 1x1 far-depth fallback (R32Float = 1e6) so soft-particles safely work even without pre-linearized depth
    const float farVal{1e6f};
    auto fbTex{device_->CreateTexture({
        .label = "GpuParticleFallbackDepth",
        .size = {1, 1, 1},
        .mipLevelCount = 1,
        .sampleCount = 1,
        .dimension = rhi::TextureDimension::Tex2D,
        .format = rhi::Format::R32Float,
        .usage = rhi::TextureUsage::TextureBinding | rhi::TextureUsage::CopyDst,
    })};
    if (!fbTex) return std::unexpected(fbTex.error());
    device_->WriteTexture({.texture = fbTex->Get()}, std::as_bytes(std::span<const float, 1>{&farVal, 1}),
                          {.offset = 0, .bytesPerRow = 4, .rowsPerImage = 1}, {1, 1, 1});
    auto fbView{device_->CreateTextureView(fbTex->Get(), {.label = "GpuParticleFallbackDepthView"})};
    if (!fbView) return std::unexpected(fbView.error());
    fallbackDepthTex_ = std::move(*fbTex);
    fallbackDepthView_ = std::move(*fbView);

    const std::array<rhi::BindGroupLayoutEntry, 3> rndEntries{{
        rhi::BindGroupLayoutEntry::UniformBuffer(0, rhi::ShaderStage::VertexFragment, false, sizeof(RenderUniforms)),
        rhi::BindGroupLayoutEntry::StorageBuffer(1, rhi::ShaderStage::Vertex, true),
        rhi::BindGroupLayoutEntry::Texture(2, rhi::ShaderStage::Fragment, rhi::TextureSampleType::UnfilterableFloat,
                                           rhi::TextureViewDimension::View2D),
    }};
    auto rBgl{device_->CreateBindGroupLayout({.label = "GpuParticleRenderBGL", .entries = rndEntries})};
    if (!rBgl) return std::unexpected(rBgl.error());
    renderBgl_ = std::move(*rBgl);

    RebuildRenderBindGroup(fallbackDepthView_.Get());
    if (!renderBg_) return std::unexpected("GpuParticleSystem failed to create render bind group");

    const std::array<rhi::BindGroupLayoutHandle, 1> rLayouts{renderBgl_.Get()};
    auto rPl{device_->CreatePipelineLayout({.label = "GpuParticleRenderPL", .bindGroupLayouts = rLayouts})};
    if (!rPl) return std::unexpected(rPl.error());

    const std::array<rhi::ColorTargetState, 1> colorTargets{{
        {.format = hdrFormat,
         .blend = additiveBlend ? rhi::BlendState::Additive() : rhi::BlendState::AlphaBlend(),
         .writeMask = rhi::ColorWriteMask::All},
    }};
    const rhi::DepthStencilState depthStencil{
        .format = rhi::Format::Depth32Float,
        .depthWriteEnabled = false,
        .depthCompare = rhi::CompareOp::LessEqual,
    };
    auto rPipe{device_->CreateRenderPipeline({
        .label = "GpuParticleRenderPipeline",
        .layout = rPl->Get(),
        .vertexShader = rndShader->Get(),
        .vertexEntry = "vs_particle",
        .vertexBuffers = {},
        .fragmentShader = rndShader->Get(),
        .fragmentEntry = "fs_particle",
        .colorTargets = colorTargets,
        .depthStencil = depthStencil,
        .topology = rhi::Topology::TriangleList,
        .cullMode = rhi::CullMode::None,
        .sampleCount = std::max(1u, sampleCount),
    })};
    if (!rPipe) return std::unexpected(rPipe.error());
    renderPipeline_ = std::move(*rPipe);

    initialized_ = true;
    return {};
}

void GpuParticleSystem::Shutdown() noexcept {
    if (particleBuffer_) {
        core::MemoryTracker::Instance().TrackBufferFree(static_cast<uint64_t>(maxParticles_) * sizeof(GpuParticle));
    }
    renderPipeline_.Reset();
    renderBg_.Reset();
    renderBgl_.Reset();
    simPipeline_.Reset();
    simBg_.Reset();
    simBgl_.Reset();
    renderUniformBuffer_.Reset();
    simUniformBuffer_.Reset();
    particleBuffer_.Reset();
    fallbackDepthView_.Reset();
    fallbackDepthTex_.Reset();
    boundDepthView_ = nullptr;
    device_ = nullptr;
    writeCursor_ = 0;
    initialized_ = false;
}

void GpuParticleSystem::Emit(std::span<const GpuParticle> spawns) {
    if (!initialized_ || !device_ || spawns.empty()) {
        return;
    }
    size_t remaining{spawns.size()};
    size_t offset{0};
    while (remaining > 0) {
        const uint32_t avail{maxParticles_ - writeCursor_};
        const uint32_t chunk{static_cast<uint32_t>(std::min<size_t>(remaining, avail))};
        const uint64_t byteOffset{static_cast<uint64_t>(writeCursor_) * sizeof(GpuParticle)};
        device_->WriteBuffer(particleBuffer_.Get(), spawns.subspan(offset, chunk), byteOffset);
        writeCursor_ = (writeCursor_ + chunk) % maxParticles_;
        offset += chunk;
        remaining -= chunk;
    }
}

void GpuParticleSystem::Simulate(rhi::CommandEncoder& encoder, float dt) {
    if (!initialized_ || !device_ || dt <= 0.0f || weatherBox_) {
        return;
    }
    elapsedSec_ += dt;
    const SimUniforms ubo{
        .simParams = glm::vec4{dt, static_cast<float>(maxParticles_), elapsedSec_, 0.0f},
        .carWakePosRadius = carWakePosRadius_,
        .carWakeVelSpeed = carWakeVelSpeed_,
    };
    device_->WriteBufferValue(simUniformBuffer_.Get(), ubo, 0);

    auto pass{encoder.BeginComputePass({.label = "GpuParticleSimPass"})};
    if (!pass) {
        return;
    }
    pass.SetPipeline(simPipeline_.Get());
    pass.SetBindGroup(0, simBg_.Get());
    pass.Dispatch((maxParticles_ + 63u) / 64u, 1u, 1u);
    pass.End();
}

void GpuParticleSystem::SimulateWeather(rhi::CommandEncoder& encoder, const glm::vec3& camPos, float dt, uint32_t mode,
                                        float intensity, const glm::vec3& windVel) {
    if (!initialized_ || !device_ || dt <= 0.0f || !weatherBox_) {
        return;
    }
    elapsedSec_ += dt;
    const WeatherSimUniforms ubo{
        .camPosDt = glm::vec4{camPos, dt},
        .boxParams = glm::vec4{20.0f, 11.0f, 20.0f, static_cast<float>(mode)},
        .windTime = glm::vec4{windVel, elapsedSec_},
        .counts = glm::vec4{static_cast<float>(maxParticles_), std::clamp(intensity, 0.0f, 1.0f), 0.0f, 0.0f},
    };
    device_->WriteBufferValue(simUniformBuffer_.Get(), ubo, 0);

    auto pass{encoder.BeginComputePass({.label = "GpuWeatherSimPass"})};
    if (!pass) {
        return;
    }
    pass.SetPipeline(simPipeline_.Get());
    pass.SetBindGroup(0, simBg_.Get());
    pass.Dispatch((maxParticles_ + 63u) / 64u, 1u, 1u);
    pass.End();
}

void GpuParticleSystem::RebuildRenderBindGroup(rhi::TextureViewHandle depthView) noexcept {
    if (!device_ || !renderBgl_ || !renderUniformBuffer_ || !particleBuffer_ || !depthView) {
        return;
    }
    if (depthView == boundDepthView_ && renderBg_) {
        return;
    }
    const uint64_t bufSize{static_cast<uint64_t>(maxParticles_) * sizeof(GpuParticle)};
    const std::array<rhi::BindGroupEntry, 3> rBgEntries{{
        rhi::BindGroupEntry::Buffer(0, renderUniformBuffer_.Get(), 0, sizeof(RenderUniforms)),
        rhi::BindGroupEntry::Buffer(1, particleBuffer_.Get(), 0, bufSize),
        rhi::BindGroupEntry::TextureView(2, depthView),
    }};
    if (auto rBg{device_->CreateBindGroup(
            {.label = "GpuParticleRenderBG", .layout = renderBgl_.Get(), .entries = rBgEntries})};
        rBg) {
        renderBg_ = std::move(*rBg);
        boundDepthView_ = depthView;
    }
}

void GpuParticleSystem::SetLinearDepthView(rhi::TextureViewHandle linearDepthView) noexcept {
    if (!initialized_) {
        return;
    }
    RebuildRenderBindGroup(linearDepthView ? linearDepthView : fallbackDepthView_.Get());
}

void GpuParticleSystem::Render(rhi::RenderPassEncoder& pass, const glm::mat4& viewProj, const glm::vec3& camRight,
                               const glm::vec3& camUp) {
    if (!initialized_ || !device_ || !pass || !renderBg_) {
        return;
    }
    const RenderUniforms ubo{
        .viewProj = viewProj,
        .camRight = glm::vec4{camRight, 0.0f},
        .camUp = glm::vec4{camUp, 0.0f},
        .renderParams = glm::vec4{additiveBlend_ ? 1.0f : 0.0f, 0.65f, elapsedSec_, 0.0f},
        .sunDirIntensity = sunDirIntensity_,
        .sunColor = sunColor_,
        .ambientSkyColor = ambientSkyColor_,
        .headlightPosDir = headlightPosDir_,
    };
    device_->WriteBufferValue(renderUniformBuffer_.Get(), ubo, 0);

    pass.SetPipeline(renderPipeline_.Get());
    pass.SetBindGroup(0, renderBg_.Get());
    pass.Draw(6u, maxParticles_, 0u, 0u);
}

} // namespace bgl::gpu
