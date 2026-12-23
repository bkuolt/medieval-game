/**
 * @file Scene.hpp
 * @brief Scene graph node hierarchy, PBR material definitions, and std::pmr vertex storage with RHI GPU resources.
 */
#ifndef BGL_SCENE_SCENE_HPP
#define BGL_SCENE_SCENE_HPP

#include "core/Types.hpp"
#include "rhi/Handles.hpp"
#include "rhi/Types.hpp"
#include "scene/Animation.hpp"
#include "scene/NodeComponents.hpp"
#include "scene/TextureDecoder.hpp"
#include <array>
#include <glm/glm.hpp>
#include <memory>
#include <memory_resource>
#include <span>
#include <string>
#include <vector>

namespace bgl::scene {

struct TextureGpuResource {
    rhi::UniqueTexture texture{};
    rhi::UniqueTextureView view{};
    rhi::SamplerHandle sampler{};
    uint32_t width{0};
    uint32_t height{0};
    size_t vramBytes{0};
    KtxTranscodeTarget format{KtxTranscodeTarget::Rgba32};
};

struct CpuImage {
    uint32_t width{0};
    uint32_t height{0};
    std::vector<uint8_t> rgba{};
    bool isCompressed{false};
    KtxTranscodeTarget compressionFormat{KtxTranscodeTarget::Rgba32};
    std::vector<DecodedMipLevel> mipLevels{};
    std::vector<uint8_t> ktx2SourceBytes{};
};

/**
 * @enum LightType
 * @brief Punctual light source type from glTF 2.0 KHR_lights_punctual extension.
 */
enum class LightType : uint32_t { Directional = 0, Point = 1, Spot = 2 };

/**
 * @struct PunctualLight
 * @brief Punctual light source definition (KHR_lights_punctual).
 */
struct PunctualLight {
    std::string name{};
    LightType type{LightType::Directional};
    glm::vec3 color{1.0f, 0.98f, 0.95f};
    float intensity{1.0f};           ///< Illuminance in lux (Directional) or luminous intensity in candela (Point/Spot)
    float range{0.0f};               ///< Cutoff distance (>0) or 0 for infinite range
    float innerConeAngle{0.0f};      ///< Spot light inner cone half-angle in radians
    float outerConeAngle{0.785398f}; ///< Spot light outer cone half-angle in radians (default pi/4)
};

enum class AlphaMode : uint32_t { Opaque = 0, Mask = 1, Blend = 2 };

/**
 * @struct SceneCamera
 * @brief Camera parameters parsed from glTF asset (perspective / orthographic).
 */
struct SceneCamera {
    std::string name{};
    bool isPerspective{true};
    float yfov{0.785398f};
    float znear{0.1f};
    float zfar{1000.0f};
    float xmag{1.0f};
    float ymag{1.0f};
    glm::mat4 worldTransform{1.0f};
    int nodeIndex{-1};
};

struct Material {
    std::string name{};

    // 1. Core PBR Metallic-Roughness
    glm::vec4 baseColorFactor{1.0f};
    int baseColorTextureIndex{-1};
    float metallicFactor{1.0f};
    float roughnessFactor{1.0f};
    int metallicRoughnessTextureIndex{-1};

    // 2. Normal, Bump & Occlusion
    int normalTextureIndex{-1};
    float normalScale{1.0f};
    float bumpScale{1.0f};
    int occlusionTextureIndex{-1};
    float occlusionStrength{1.0f};

    // 2b. Per-channel KHR_texture_transform UV parameters
    struct UvTransform {
        glm::vec2 offset{0.0f, 0.0f};
        glm::vec2 scale{1.0f, 1.0f};
        float rotation{0.0f};
    };
    UvTransform baseColorUvTransform{};
    UvTransform metallicRoughnessUvTransform{};
    UvTransform normalUvTransform{};
    UvTransform occlusionUvTransform{};
    UvTransform emissiveUvTransform{};

    // 3. Emissive & Extensions
    glm::vec3 emissiveFactor{0.0f};
    int emissiveTextureIndex{-1};
    float emissiveStrength{1.0f};

    // 4. Alpha & Culling
    AlphaMode alphaMode{AlphaMode::Opaque};
    float alphaCutoff{0.5f};
    bool doubleSided{false};
    bool unlit{false};

    // 5. Clearcoat (Car paint lacquer)
    float clearcoatFactor{0.0f};
    float clearcoatRoughnessFactor{0.0f};
    int clearcoatTextureIndex{-1};

    // 6. Transmission & IOR (Glass / transparency)
    float transmissionFactor{0.0f};
    int transmissionTextureIndex{-1};
    float ior{1.5f};

    // 7. Sheen (Fabric / velvet)
    glm::vec3 sheenColorFactor{0.0f};
    float sheenRoughnessFactor{0.0f};
    int sheenColorTextureIndex{-1};

    // 8. Specular (KHR_materials_specular)
    float specularFactor{1.0f};
    glm::vec3 specularColorFactor{1.0f};
    int specularTextureIndex{-1};

    // 9. Volume & Transmission (KHR_materials_volume)
    float thicknessFactor{0.0f};
    int thicknessTextureIndex{-1};
    float attenuationDistance{1e9f};
    glm::vec3 attenuationColor{1.0f};

    // 10. Iridescence & Anisotropy (KHR_materials_iridescence / KHR_materials_anisotropy)
    float iridescenceFactor{0.0f};
    float iridescenceIor{1.3f};
    float iridescenceThicknessMinimum{100.0f};
    float iridescenceThicknessMaximum{400.0f};
    float anisotropyStrength{0.0f};
    float anisotropyRotation{0.0f};
};

/**
 * @struct LodSubMesh
 * @brief Index buffer slice and error metric for a single geometry LOD tier.
 */
struct LodSubMesh {
    uint32_t firstIndex{0};
    uint32_t indexCount{0};
    float errorMetric{0.0f};
};

/**
 * @struct MeshPrimitive
 * @brief PMR-backed mesh primitive holding GPU vertices, indices, multi-tier LOD slices, and RHI GPU buffers.
 */
struct MeshPrimitive {
    std::pmr::vector<core::Vertex> vertices;
    std::pmr::vector<core::Vertex> baseVertices;
    std::pmr::vector<uint32_t> indices;
    std::array<std::vector<uint32_t>, 4> lodIndices{};
    std::array<LodSubMesh, 4> lodLevels{};
    std::vector<MorphTarget> morphTargets{};
    mutable bool morphDirty{false};
    core::AABB boundingBox{};
    int materialIndex{-1};

    rhi::IndexFormat indexFormat{rhi::IndexFormat::Uint32};
    rhi::UniqueBuffer gpuVertexBuffer{};
    rhi::UniqueBuffer gpuIndexBuffer{};
    rhi::UniqueBuffer gpuWireframeIndexBuffer{};
    uint64_t gpuVertexBufferSize{0};
    uint64_t gpuIndexBufferSize{0};
    uint64_t gpuWireframeIndexBufferSize{0};
    uint32_t wireframeIndexCount{0};
    rhi::UniqueBuffer gpuUniformBuffer{};
    uint64_t gpuUniformBufferSize{0};
    rhi::UniqueBuffer gpuMorphDeltaBuffer{};
    uint64_t gpuMorphDeltaBufferSize{0};
    uint32_t gpuMorphTargetCount{0};
    uint32_t gpuMorphVertexCount{0};
    rhi::UniqueBindGroup gpuBindGroup{};

    explicit MeshPrimitive(std::pmr::memory_resource* mr = std::pmr::get_default_resource());
    MeshPrimitive(const MeshPrimitive& other);
    MeshPrimitive& operator=(const MeshPrimitive& other);
    MeshPrimitive(MeshPrimitive&& other) noexcept;
    MeshPrimitive& operator=(MeshPrimitive&& other) noexcept;
    ~MeshPrimitive();

    void ReleaseGpu() noexcept;

    /**
     * @brief Compute MikkTSpace/Lengyel tangent vectors and handedness from triangle UVs and positions.
     */
    void ComputeTangents();

    /**
     * @brief Generate multi-level geometry LOD index buffers (LOD0..LOD3) via spatial vertex clustering
     *        and topology-preserving edge decimation.
     */
    void GenerateLODs();

    /**
     * @brief Resolves the active index-buffer slice for a requested LOD tier [0..3], falling back to LOD0.
     */
    [[nodiscard]] LodSubMesh GetLodSlice(uint32_t level) const noexcept {
        const size_t idx{std::min<size_t>(level, 3)};
        if (lodLevels[idx].indexCount > 0) {
            return lodLevels[idx];
        }
        if (lodLevels[0].indexCount > 0) {
            return lodLevels[0];
        }
        return LodSubMesh{.firstIndex = 0, .indexCount = static_cast<uint32_t>(indices.size()), .errorMetric = 0.0f};
    }

    /**
     * @brief Apply morph target deltas weighted by active weights onto vertices.
     */
    void ApplyMorphTargets(std::span<const float> weights);
};

/**
 * @struct Mesh
 * @brief Shared mesh resource containing one or more mesh primitives.
 * Enables zero-copy instancing where multiple SceneNodes share the same geometry.
 */
struct Mesh {
    std::string name{};
    std::vector<MeshPrimitive> primitives{};
};

/**
 * @enum NodeDirtyFlags
 * @brief Granular transform/bounds invalidation flags for incremental scene updates.
 */
enum class NodeDirtyFlags : uint8_t {
    None = 0,
    Local = 1u << 0u,
    World = 1u << 1u,
    Bounds = 1u << 2u,
    Spatial = 1u << 3u,
    All = 0x0Fu,
};

struct Scene;

/**
 * @class SceneNode
 * @brief Hierarchical node in the scene graph.
 */
class SceneNode {
public:
    struct TransformInheritFlags {
        bool position{true};
        bool rotation{true};
        bool scale{true};
    };

    std::string name{};
    int nodeIndex{-1};
    int cameraIndex{-1};
    int lightIndex{-1};             ///< Optional index into Scene::lights (KHR_lights_punctual)
    int skinIndex{-1};              ///< Optional index into Scene::skins (Skeletal skinning)
    int attachedJointNodeIndex{-1}; ///< Optional joint node index driving world attachment

    std::weak_ptr<SceneNode> parent{};
    uint16_t hierarchyDepth{0};
    uint8_t dirtyFlags{static_cast<uint8_t>(NodeDirtyFlags::All)};
    bool queuedDirty{false};
    bool active{true};
    bool visible{true};
    uint32_t layerMask{0xFFFFFFFFu};
    uint64_t tagMask{0};
    TransformInheritFlags inheritFlags{};

    // Decoupled TRS local transform
    glm::vec3 translation{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; // Identity quaternion
    glm::vec3 scale{1.0f};
    std::vector<float> morphWeights{};

    glm::mat4 localTransform{1.0f};
    glm::mat4 worldTransform{1.0f};
    core::AABB worldAABB{};

    /// Optional per-instance local transforms parsed from EXT_mesh_gpu_instancing.
    std::vector<glm::mat4> instanceTransforms{};
    /// Optional per-instance custom data (RGB = linear tint [0.85..1.15], A = wind phase [0..6.28]).
    std::vector<glm::vec4> instanceCustomData{};
    /// Cached world-space AABBs per instance (updated in SceneNode::UpdateTransforms).
    std::vector<core::AABB> cachedWorldInstanceAABBs{};

    [[nodiscard]] bool IsZeroScale() const noexcept {
        return std::abs(scale.x) <= 1e-6f || std::abs(scale.y) <= 1e-6f || std::abs(scale.z) <= 1e-6f;
    }

    /// Shared mesh resource if instantiated from glTF meshes
    std::shared_ptr<Mesh> mesh{nullptr};

    /// Spatial & Shadow hints for static vs dynamic partitioning and distance culling
    bool isDynamic{false};
    bool castsShadow{true};
    bool canOcclude{true};
    float maxRenderDistance{0.0f};

    /// Fallback primitives for standalone / procedural geometry
    std::vector<MeshPrimitive> primitives{};

    std::vector<std::shared_ptr<SceneNode>> children{};

    [[nodiscard]] std::span<const MeshPrimitive> GetPrimitives() const noexcept {
        if (mesh)
            return mesh->primitives;
        return primitives;
    }

    [[nodiscard]] std::span<MeshPrimitive> GetPrimitives() noexcept {
        if (mesh)
            return mesh->primitives;
        return primitives;
    }

    void UpdateLocalTransform() noexcept;
    void ApplyMorphWeights();
    void UpdateTransforms(const glm::mat4& parentTransform = glm::mat4{1.0f});
    [[nodiscard]] glm::vec3 WorldPosition() const noexcept { return glm::vec3{worldTransform[3]}; }
    [[nodiscard]] static std::shared_ptr<SceneNode> FindByName(const std::shared_ptr<SceneNode>& root,
                                                               std::string_view targetName) noexcept;
    static void AttachChild(const std::shared_ptr<SceneNode>& parent, const std::shared_ptr<SceneNode>& child,
                            Scene* ownerScene = nullptr);
    void MarkDirty(uint8_t flags, Scene* ownerScene = nullptr) noexcept;
    void SetTranslation(const glm::vec3& t, Scene* ownerScene = nullptr) noexcept {
        translation = t;
        MarkDirty(static_cast<uint8_t>(NodeDirtyFlags::All), ownerScene);
    }
    void SetRotation(const glm::quat& r, Scene* ownerScene = nullptr) noexcept {
        rotation = r;
        MarkDirty(static_cast<uint8_t>(NodeDirtyFlags::All), ownerScene);
    }
    void SetScale(const glm::vec3& s, Scene* ownerScene = nullptr) noexcept {
        scale = s;
        MarkDirty(static_cast<uint8_t>(NodeDirtyFlags::All), ownerScene);
    }
};

/**
 * @struct Scene
 * @brief Root scene representation containing node hierarchy, materials, lights, cameras, and textures.
 */
struct Scene {
    std::vector<std::shared_ptr<SceneNode>> rootNodes{};
    std::vector<std::shared_ptr<SceneNode>> allNodes{};
    std::vector<std::shared_ptr<Mesh>> meshes{};
    std::vector<Material> materials{};
    std::vector<PunctualLight> lights{};
    std::vector<SceneCamera> cameras{};
    std::vector<CpuImage> cpuImages{};
    std::vector<TextureGpuResource> gpuTextures{};
    std::vector<Animation> animations{};
    std::vector<Skin> skins{};
    std::vector<AnimatorState> animators{};
    NodeComponentPool<AudioEmitterComponent> audioEmitters{};
    NodeComponentPool<ColliderComponent> colliders{};
    std::vector<SceneNode*> dirtyNodesScratch_{};
    int activeAnimationIndex{-1};
    float animationTime{0.0f};
    bool animationPlaying{true};
    uint64_t transformVersion_{0};
    uint64_t staticTransformVersion_{0};
    uint64_t dynamicTransformVersion_{0};
    core::AABB sceneAABB{};

    ~Scene();
    void Update();
    void UpdateDirty();
    void UpdateAnimation(float deltaTime);
    void EvaluateAnimation(size_t animIndex, float time);
    void EvaluateAnimationBlend(size_t animA, float timeA, size_t animB, float timeB, float alpha);
    void SetAnimation(int index) noexcept;
    size_t AddAnimator(int initialAnim = -1, bool loop = true);
    void CrossfadeAnimator(size_t animatorIdx, int targetAnimIndex, float durationSec);
    bool DetachNode(const std::shared_ptr<SceneNode>& node);
};

} // namespace bgl::scene

#endif // BGL_SCENE_SCENE_HPP
