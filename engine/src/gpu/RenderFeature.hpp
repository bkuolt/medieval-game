/**
 * @file RenderFeature.hpp
 * @brief Modular render pass hook interface decoupled from EngineCore inheritance.
 */
#ifndef BGL_GPU_RENDERFEATURE_HPP
#define BGL_GPU_RENDERFEATURE_HPP

#include "gpu/Pipeline.hpp"
#include "rhi/CommandList.hpp"
#include <glm/glm.hpp>
#include <string_view>

namespace bgl::gpu {

/**
 * @class IRenderFeature
 * @brief Pluggable rendering extension executed at well-defined HDR/shadow/overlay pass points.
 */
class IRenderFeature {
public:
    virtual ~IRenderFeature() = default;

    [[nodiscard]] virtual std::string_view Name() const noexcept = 0;
    [[nodiscard]] virtual bool NeedsOpaqueSnapshot() const noexcept { return false; }

    virtual void OnShadowPass(rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj) {
        (void)shadowPass;
        (void)lightViewProj;
    }

    virtual void OnOpaquePass(rhi::RenderPassEncoder& hdrPass, const FrameView& view) {
        (void)hdrPass;
        (void)view;
    }

    virtual void OnTransparentPass(rhi::RenderPassEncoder& transparentPass, const FrameView& view) {
        (void)transparentPass;
        (void)view;
    }

    virtual void OnPrepareOverlay() {}

    virtual void OnOverlayPass(rhi::RenderPassEncoder& swapchainPass) { (void)swapchainPass; }
};

} // namespace bgl::gpu

#endif // BGL_GPU_RENDERFEATURE_HPP
