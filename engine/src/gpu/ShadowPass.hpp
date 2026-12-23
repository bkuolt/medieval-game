/**
 * @file ShadowPass.hpp
 * @brief Directional 2048x2048 PCF shadow map depth pre-pass with alpha testing.
 */
#ifndef BGL_GPU_SHADOWPASS_HPP
#define BGL_GPU_SHADOWPASS_HPP

#include "core/Types.hpp"
#include "gpu/DrawHelpers.hpp"
#include "gpu/Handle.hpp"
#include "gpu/Uniforms.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"
#include "scene/Quadtree.hpp"
#include "scene/Scene.hpp"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <limits>
#include <unordered_map>
#include <vector>

namespace bgl::gpu {

class ShadowPass {
public:
    static constexpr uint32_t kShadowMapSize{2048};

    ShadowPass() = default;
    ~ShadowPass();

    ShadowPass(const ShadowPass&) = delete;
    ShadowPass& operator=(const ShadowPass&) = delete;
    ShadowPass(ShadowPass&& other) noexcept;
    ShadowPass& operator=(ShadowPass&& other) noexcept;

    /**
     * @brief Initializes shadow depth target, PCF sampler, shared 3-group pipeline layout, and dynamic UBO ring.
     */
    core::Result<void> Initialize(rhi::Device* device, rhi::BindGroupLayoutHandle perDrawBgl,
                                  rhi::BindGroupLayoutHandle materialBgl, rhi::BindGroupLayoutHandle skinBgl,
                                  rhi::BindGroupHandle dummySkinBindGroup);
    core::Result<void> ReloadShader();
    void Shutdown() noexcept;

    /**
     * @brief Computes scene-enclosing directional light-space projection matrix.
     */
    [[nodiscard]] static glm::mat4 ComputeDirectionalLightMatrix(const core::AABB& sceneBounds,
                                                                 const glm::vec3& lightDir) noexcept;

    /**
     * @brief Computes a texel-snapped directional shadow matrix tightly focused around a world point.
     */
    [[nodiscard]] static glm::mat4 ComputeFocusedLightMatrix(const glm::vec3& focusCenter, float focusRadius,
                                                             const core::AABB& sceneBounds,
                                                             const glm::vec3& lightDir) noexcept;

    void SetFocusRegion(const glm::vec3& center, float radius) noexcept {
        focusCenter_ = center;
        focusRadius_ = std::max(0.0f, radius);
    }
    void ClearFocusRegion() noexcept { focusRadius_ = 0.0f; }

    /** @brief Enables or disables 3-cascade atlas CSM rendering (splits in meters). */
    void SetCascadeSplits(std::array<float, 3> splits, bool enabled = true) noexcept {
        cascadeSplits_ = splits;
        cascadedMode_ = enabled;
        dirty_ = true;
    }
    [[nodiscard]] bool IsCascadedMode() const noexcept { return cascadedMode_; }
    [[nodiscard]] const std::array<glm::mat4, 3>& GetCascadeViewProjMatrices() const noexcept {
        return cascadeViewProj_;
    }
    [[nodiscard]] const std::array<float, 3>& GetCascadeSplits() const noexcept { return cascadeSplits_; }

    /**
     * @brief Marks the cached shadow map dirty so the next Render() call re-renders depth.
     */
    void MarkDirty() noexcept { dirty_ = true; }

    /**
     * @brief Clears the shadow depth map to 1.0 (unshadowed) if not already cleared.
     */
    void Clear(rhi::CommandEncoder& encoder);

    /**
     * @brief Records directional shadow map depth pre-pass (cached for static scenes).
     */
    void Render(rhi::CommandEncoder& encoder, scene::Scene& scene, const glm::vec3& lightDir,
                const scene::Quadtree* spatialIndex = nullptr, uint64_t skinFrameId = 0, float windStrength = 0.0f,
                float windTimeSec = 0.0f,
                const std::function<void(rhi::RenderPassEncoder&, const glm::mat4&)>& extraCasters = {});

    [[nodiscard]] rhi::TextureViewHandle GetShadowMapView() const noexcept { return shadowTextureView_.Get(); }
    [[nodiscard]] rhi::SamplerHandle GetShadowSampler() const noexcept { return shadowSampler_.Get(); }
    [[nodiscard]] glm::mat4 GetLightViewProjMatrix() const noexcept { return lightViewProj_; }
    [[nodiscard]] bool IsInitialized() const noexcept {
        return static_cast<bool>(shadowPipeline_) && static_cast<bool>(instanceBuffer_.GetBuffer());
    }

private:
    struct ShadowDrawItem {
        const scene::MeshPrimitive* prim{nullptr};
        rhi::BindGroupHandle skinBindGroup{};
        uint32_t dynamicOffset{0};
        uint32_t instanceStart{0};
        uint32_t instanceCount{1};
        uint8_t lodLevel{1};
        core::AABB worldBox{};
        float boundingRadius{0.0f};
    };

    core::Result<void> CreatePipeline(bool validateScope);
    void MoveFrom(ShadowPass& other) noexcept;

    rhi::Device* device_{nullptr};

    RenderPipelineHandle shadowPipeline_{};
    PipelineLayoutHandle pipelineLayout_{};
    TextureHandle shadowTexture_{};
    TextureViewHandle shadowTextureView_{};
    SamplerHandle shadowSampler_{};
    rhi::BindGroupHandle dummySkinBindGroup_{};

    DynamicUniformRing<PerDrawUniforms> perDrawRing_{};
    DynamicInstanceBuffer instanceBuffer_{};
    std::vector<scene::QuadtreeItem> visibleItemsScratch_{};
    std::vector<ShadowDrawItem> drawItemsScratch_{};
    std::vector<PerDrawUniforms> perDrawScratch_{};
    std::vector<PerDrawUniforms> cascadePerDrawScratch_{};
    std::vector<glm::mat4> instanceTransformsScratch_{};
    std::unordered_map<const scene::SceneNode*, InstanceSlice> nodeInstanceStartScratch_{};

    glm::vec3 focusCenter_{0.0f};
    float focusRadius_{0.0f};
    bool cascadedMode_{false};
    std::array<float, 3> cascadeSplits_{25.0f, 95.0f, 350.0f};
    std::array<glm::mat4, 3> cascadeViewProj_{glm::mat4{1.0f}, glm::mat4{1.0f}, glm::mat4{1.0f}};
    glm::vec3 lastFocusCenter_{0.0f};
    float lastFocusRadius_{0.0f};
    glm::mat4 lightViewProj_{1.0f};
    bool dirty_{true};
    bool cleared_{false};
    const scene::Scene* lastScene_{nullptr};
    uint64_t lastTransformVersion_{std::numeric_limits<uint64_t>::max()};
    glm::vec3 lastLightDir_{0.0f};
    float lastWindTime_{0.0f};
    float lastWindStrength_{0.0f};
};

} // namespace bgl::gpu

#endif // BGL_GPU_SHADOWPASS_HPP
