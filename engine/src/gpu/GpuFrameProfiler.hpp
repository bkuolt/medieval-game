/**
 * @file GpuFrameProfiler.hpp
 * @brief Lightweight triple-buffered GPU TimestampQuery pass profiler (no-ops cleanly if unsupported).
 */
#ifndef BGL_GPU_GPUFRAMEPROFILER_HPP
#define BGL_GPU_GPUFRAMEPROFILER_HPP

#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bgl::gpu {

struct GpuPassTiming {
    std::string label{};
    float gpuMs{0.0f};
};

class GpuFrameProfiler {
public:
    static constexpr uint32_t kMaxPasses{16u};
    static constexpr uint32_t kMaxQueries{kMaxPasses * 2u};
    static constexpr uint32_t kRingSize{3u};

    GpuFrameProfiler() = default;
    ~GpuFrameProfiler();

    GpuFrameProfiler(const GpuFrameProfiler&) = delete;
    GpuFrameProfiler& operator=(const GpuFrameProfiler&) = delete;

    void Initialize(rhi::Device* device) noexcept;
    void Shutdown() noexcept;

    [[nodiscard]] bool IsSupported() const noexcept { return supported_; }

    /// Starts recording a new frame's GPU timestamp passes.
    void BeginFrame() noexcept;

    /// Allocates a timestamp query pair for a named pass and returns PassTimestampWrites if active.
    [[nodiscard]] std::optional<rhi::PassTimestampWrites> BeginPass(std::string_view label) noexcept;

    /// Resolves recorded queries for this frame and queues async copy to the current ring readback buffer.
    void ResolveFrame(rhi::CommandEncoder& encoder) noexcept;

    /// Polls any ready async timestamp readback buffer and updates smoothed per-pass timings.
    void PollReadback() noexcept;

    [[nodiscard]] const std::vector<GpuPassTiming>& GetTimings() const noexcept { return smoothedTimings_; }
    [[nodiscard]] float GetTotalGpuMs() const noexcept { return totalGpuMs_; }

private:
    struct MapState {
        std::atomic<bool> alive{true};
        std::atomic<bool> inFlight{false};
        GpuFrameProfiler* owner{nullptr};
        uint32_t slot{0u};
    };

    struct FrameSlot {
        rhi::UniqueQuerySet querySet{};
        rhi::UniqueBuffer resolveBuf{};
        rhi::UniqueBuffer readbackBuf{};
        std::array<std::string, kMaxPasses> labels{};
        uint32_t passCount{0u};
        bool copyQueued{false};
        std::shared_ptr<MapState> mapState{};
    };

    rhi::Device* device_{nullptr};
    bool supported_{false};
    float timestampPeriodNs_{1.0f};
    uint32_t writeSlot_{0u};
    std::array<FrameSlot, kRingSize> slots_{};
    std::vector<GpuPassTiming> smoothedTimings_{};
    float totalGpuMs_{0.0f};
};

} // namespace bgl::gpu

#endif // BGL_GPU_GPUFRAMEPROFILER_HPP
