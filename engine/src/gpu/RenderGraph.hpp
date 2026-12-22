/**
 * @file RenderGraph.hpp
 * @brief Declarative DAG FrameGraph with dead-pass culling and transient GPU texture aliasing.
 */
#ifndef BGL_GPU_RENDERGRAPH_HPP
#define BGL_GPU_RENDERGRAPH_HPP

#include "core/Types.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "rhi/Handles.hpp"
#include "rhi/Types.hpp"
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace bgl::gpu {

struct RGTextureDesc {
    uint32_t width{1};
    uint32_t height{1};
    rhi::Format format{rhi::Format::RGBA16Float};
    uint32_t sampleCount{1};
    rhi::TextureUsage usage{rhi::TextureUsage::RenderAttachment | rhi::TextureUsage::TextureBinding};
    std::string debugName{};

    [[nodiscard]] bool CompatibleForAliasing(const RGTextureDesc& o) const noexcept {
        return width == o.width && height == o.height && format == o.format && sampleCount == o.sampleCount &&
               usage == o.usage;
    }
};

struct RGTextureHandle {
    uint32_t id{std::numeric_limits<uint32_t>::max()};
    [[nodiscard]] constexpr bool IsValid() const noexcept { return id != std::numeric_limits<uint32_t>::max(); }
    [[nodiscard]] constexpr bool operator==(const RGTextureHandle&) const noexcept = default;
};

struct RGTextureBinding {
    rhi::TextureHandle texture{};
    rhi::TextureViewHandle view{};
};

class RenderGraph;

/**
 * @class RGPassBuilder
 * @brief Declares resource reads/writes and side-effect flags during pass setup.
 */
class RGPassBuilder {
public:
    RGTextureHandle ReadTexture(RGTextureHandle handle);
    RGTextureHandle WriteColor(RGTextureHandle handle);
    RGTextureHandle WriteDepth(RGTextureHandle handle);
    void SideEffect() noexcept { hasSideEffect_ = true; }

private:
    friend class RenderGraph;
    std::vector<uint32_t> reads_{};
    std::vector<uint32_t> writes_{};
    bool hasSideEffect_{false};
};

/**
 * @class RGResourceMap
 * @brief Provides concrete RHI texture/view handles to a pass execute callback.
 */
class RGResourceMap {
public:
    [[nodiscard]] RGTextureBinding Get(RGTextureHandle handle) const noexcept;

private:
    friend class RenderGraph;
    explicit RGResourceMap(const std::vector<RGTextureBinding>& resolved) noexcept : resolved_{resolved} {}
    const std::vector<RGTextureBinding>& resolved_;
};

/**
 * @class RenderGraph
 * @brief Compiles declarative render passes into a topologically sorted DAG with transient pooling.
 */
class RenderGraph {
public:
    using ExecuteFn = std::function<void(rhi::CommandEncoder&, const RGResourceMap&)>;
    using SetupFn = std::function<void(RGPassBuilder&)>;

    explicit RenderGraph(rhi::Device* device = nullptr) noexcept : device_{device} {}
    ~RenderGraph() { Shutdown(); }

    void SetDevice(rhi::Device* device) noexcept { device_ = device; }
    void Shutdown() noexcept;

    /** @brief Clears per-frame pass and resource declarations while keeping pooled GPU textures alive. */
    void ResetFrame() noexcept;

    RGTextureHandle ImportTexture(std::string_view name, rhi::TextureHandle texture, rhi::TextureViewHandle view,
                                  const RGTextureDesc& desc);
    RGTextureHandle CreateTransient(std::string_view name, const RGTextureDesc& desc);

    void AddPass(std::string_view name, const SetupFn& setupFn, ExecuteFn executeFn);

    /** @brief Builds DAG dependencies, culls dead passes, topologically sorts, and aliases transient targets. */
    core::Result<void> Compile();

    /** @brief Allocates aliased transient textures (if device is valid) and executes surviving passes in order. */
    core::Result<void> Execute(rhi::CommandEncoder& encoder);

    [[nodiscard]] const std::vector<uint32_t>& GetCompiledOrder() const noexcept { return compiledOrder_; }
    [[nodiscard]] size_t GetPooledTextureCount() const noexcept { return texturePool_.size(); }
    [[nodiscard]] size_t GetAssignedPoolSlot(RGTextureHandle handle) const noexcept;

private:
    struct ResourceRecord {
        std::string name{};
        RGTextureDesc desc{};
        bool imported{false};
        rhi::TextureHandle importedTex{};
        rhi::TextureViewHandle importedView{};
        uint32_t firstUsePass{std::numeric_limits<uint32_t>::max()};
        uint32_t lastUsePass{0};
        size_t poolSlot{std::numeric_limits<size_t>::max()};
    };

    struct PassRecord {
        std::string name{};
        std::vector<uint32_t> reads{};
        std::vector<uint32_t> writes{};
        bool hasSideEffect{false};
        bool culled{false};
        ExecuteFn execute{};
    };

    struct PooledTextureSlot {
        RGTextureDesc desc{};
        rhi::UniqueTexture texture{};
        rhi::UniqueTextureView view{};
        uint32_t busyUntilOrderIdx{0};
        bool inUse{false};
    };

    rhi::Device* device_{nullptr};
    std::vector<ResourceRecord> resources_{};
    std::vector<PassRecord> passes_{};
    std::vector<uint32_t> compiledOrder_{};
    std::vector<PooledTextureSlot> texturePool_{};
    std::vector<RGTextureBinding> resolvedBindings_{};
    bool compiled_{false};
};

} // namespace bgl::gpu

#endif // BGL_GPU_RENDERGRAPH_HPP
