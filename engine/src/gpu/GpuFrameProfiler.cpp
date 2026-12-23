/**
 * @file GpuFrameProfiler.cpp
 * @brief Triple-buffered GPU TimestampQuery profiler implementation.
 */
#include "gpu/GpuFrameProfiler.hpp"
#include "core/Log.hpp"
#include <cmath>
#include <cstring>

namespace bgl::gpu {

GpuFrameProfiler::~GpuFrameProfiler() {
    Shutdown();
}

void GpuFrameProfiler::Initialize(rhi::Device* device) noexcept {
    Shutdown();
    if (!device || !device->IsValid() || !device->Capabilities().supportsTimestampQueries) {
        return;
    }
    device_ = device;
    timestampPeriodNs_ = device_->Capabilities().timestampPeriodNs;
    if (timestampPeriodNs_ <= 0.0f) {
        timestampPeriodNs_ = 1.0f;
    }

    for (uint32_t i{0u}; i < kRingSize; ++i) {
        auto& slot{slots_[i]};
        auto qRes{device_->CreateQuerySet({
            .label = "GpuProfiler_QS",
            .type = rhi::QueryType::Timestamp,
            .count = kMaxQueries,
        })};
        auto resBuf{device_->CreateBuffer({
            .label = "GpuProfiler_Resolve",
            .size = kMaxQueries * sizeof(uint64_t),
            .usage = rhi::BufferUsage::QueryResolve | rhi::BufferUsage::CopySrc,
        })};
        auto rbBuf{device_->CreateBuffer({
            .label = "GpuProfiler_Readback",
            .size = kMaxQueries * sizeof(uint64_t),
            .usage = rhi::BufferUsage::CopyDst | rhi::BufferUsage::MapRead,
        })};
        if (!qRes || !resBuf || !rbBuf) {
            Shutdown();
            return;
        }
        slot.querySet = std::move(*qRes);
        slot.resolveBuf = std::move(*resBuf);
        slot.readbackBuf = std::move(*rbBuf);
        slot.mapState = std::make_shared<MapState>();
        slot.mapState->owner = this;
        slot.mapState->slot = i;
    }

    supported_ = true;
    BGL_LOG_INFO("GpuFrameProfiler initialized (triple-buffered TimestampQuery, period={} ns).", timestampPeriodNs_);
}

void GpuFrameProfiler::Shutdown() noexcept {
    for (auto& slot : slots_) {
        if (slot.mapState) {
            slot.mapState->alive.store(false, std::memory_order_release);
            slot.mapState->owner = nullptr;
            slot.mapState.reset();
        }
        slot.readbackBuf.Reset();
        slot.resolveBuf.Reset();
        slot.querySet.Reset();
        slot.passCount = 0u;
        slot.copyQueued = false;
    }
    smoothedTimings_.clear();
    totalGpuMs_ = 0.0f;
    supported_ = false;
    device_ = nullptr;
}

void GpuFrameProfiler::BeginFrame() noexcept {
    if (!supported_) {
        return;
    }
    auto& slot{slots_[writeSlot_]};
    if (slot.mapState && slot.mapState->inFlight.load(std::memory_order_acquire)) {
        slot.passCount = 0u;
        return;
    }
    slot.passCount = 0u;
}

std::optional<rhi::PassTimestampWrites> GpuFrameProfiler::BeginPass(std::string_view label) noexcept {
    if (!supported_) {
        return std::nullopt;
    }
    auto& slot{slots_[writeSlot_]};
    if (!slot.querySet || slot.passCount >= kMaxPasses ||
        (slot.mapState && slot.mapState->inFlight.load(std::memory_order_acquire))) {
        return std::nullopt;
    }
    const uint32_t idx{slot.passCount++};
    slot.labels[idx] = std::string{label};
    return rhi::PassTimestampWrites{
        .querySet = slot.querySet.Get(),
        .beginningOfPassWriteIndex = idx * 2u,
        .endOfPassWriteIndex = idx * 2u + 1u,
    };
}

void GpuFrameProfiler::ResolveFrame(rhi::CommandEncoder& encoder) noexcept {
    if (!supported_) {
        return;
    }
    auto& slot{slots_[writeSlot_]};
    if (slot.passCount > 0u && slot.querySet && slot.resolveBuf && slot.readbackBuf &&
        (!slot.mapState || !slot.mapState->inFlight.load(std::memory_order_acquire))) {
        const uint32_t qCount{slot.passCount * 2u};
        encoder.ResolveQuerySet(slot.querySet.Get(), 0u, qCount, slot.resolveBuf.Get(), 0u);
        encoder.CopyBufferToBuffer(slot.resolveBuf.Get(), 0u, slot.readbackBuf.Get(), 0u, qCount * sizeof(uint64_t));
        slot.copyQueued = true;
    }
    writeSlot_ = (writeSlot_ + 1u) % kRingSize;
}

void GpuFrameProfiler::PollReadback() noexcept {
    if (!supported_ || !device_ || !device_->IsValid()) {
        return;
    }
    for (uint32_t i{0u}; i < kRingSize; ++i) {
        auto& slot{slots_[i]};
        if (!slot.mapState || slot.mapState->inFlight.load(std::memory_order_acquire) || !slot.copyQueued) {
            continue;
        }
        const uint32_t passCount{slot.passCount};
        if (passCount == 0u) {
            slot.copyQueued = false;
            continue;
        }
        slot.copyQueued = false;
        if (slot.mapState->inFlight.exchange(true, std::memory_order_acq_rel)) {
            continue;
        }
        auto stateRef{slot.mapState};
        device_->MapReadAsync(
            slot.readbackBuf.Get(), 0u, passCount * 2u * sizeof(uint64_t),
            [st = std::move(stateRef), passCount](bool ok, std::span<const std::byte> bytes) {
                if (st && st->alive.load(std::memory_order_acquire) && st->owner) {
                    auto* self{st->owner};
                    auto& s{self->slots_[st->slot]};
                    if (ok && bytes.size() >= passCount * 2u * sizeof(uint64_t)) {
                        std::array<uint64_t, kMaxQueries> ts{};
                        std::memcpy(ts.data(), bytes.data(), passCount * 2u * sizeof(uint64_t));
                        float sumMs{0.0f};
                        if (self->smoothedTimings_.size() != passCount) {
                            self->smoothedTimings_.resize(passCount);
                            for (uint32_t p{0u}; p < passCount; ++p) {
                                self->smoothedTimings_[p].label = s.labels[p];
                                self->smoothedTimings_[p].gpuMs = 0.0f;
                            }
                        }
                        for (uint32_t p{0u}; p < passCount; ++p) {
                            const uint64_t t0{ts[p * 2u]};
                            const uint64_t t1{ts[p * 2u + 1u]};
                            if (t1 >= t0) {
                                const float ms{static_cast<float>(static_cast<double>(t1 - t0) *
                                                                  static_cast<double>(self->timestampPeriodNs_) * 1e-6)};
                                if (std::isfinite(ms) && ms >= 0.0f && ms < 250.0f) {
                                    self->smoothedTimings_[p].label = s.labels[p];
                                    self->smoothedTimings_[p].gpuMs =
                                        self->smoothedTimings_[p].gpuMs * 0.85f + ms * 0.15f;
                                    sumMs += self->smoothedTimings_[p].gpuMs;
                                }
                            }
                        }
                        self->totalGpuMs_ = self->totalGpuMs_ * 0.85f + sumMs * 0.15f;
                    }
                }
                if (st) {
                    st->inFlight.store(false, std::memory_order_release);
                }
            });
    }
    device_->Poll(false);
}

} // namespace bgl::gpu
