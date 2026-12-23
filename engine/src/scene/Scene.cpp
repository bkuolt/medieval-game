/**
 * @file Scene.cpp
 * @brief Scene graph hierarchy transforms, RHI GPU resource cleanup, and node/light queries.
 */
#include "scene/Scene.hpp"
#include "core/MemoryTracker.hpp"
#include "rhi/Device.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <utility>

namespace bgl::scene {

namespace {

void ReleaseTrackedGpuBuffer(rhi::UniqueBuffer& buf, uint64_t& bytes) noexcept {
    if (buf) {
        if (bytes > 0) {
            core::MemoryTracker::Instance().TrackBufferFree(bytes);
        }
        buf.Reset();
    }
    bytes = 0;
}

} // namespace

MeshPrimitive::MeshPrimitive(std::pmr::memory_resource* mr) : vertices{mr}, baseVertices{mr}, indices{mr} {}

MeshPrimitive::MeshPrimitive(const MeshPrimitive& other)
    : vertices{other.vertices}, baseVertices{other.baseVertices}, indices{other.indices}, lodIndices{other.lodIndices},
      lodLevels{other.lodLevels}, morphTargets{other.morphTargets}, morphDirty{other.morphDirty},
      boundingBox{other.boundingBox}, materialIndex{other.materialIndex}, indexFormat{other.indexFormat},
      gpuVertexBuffer{}, gpuIndexBuffer{}, gpuWireframeIndexBuffer{}, gpuVertexBufferSize{0}, gpuIndexBufferSize{0},
      gpuWireframeIndexBufferSize{0}, wireframeIndexCount{0}, gpuUniformBuffer{}, gpuUniformBufferSize{0},
      gpuMorphDeltaBuffer{}, gpuMorphDeltaBufferSize{0}, gpuMorphTargetCount{0}, gpuMorphVertexCount{0},
      gpuBindGroup{} {}

MeshPrimitive& MeshPrimitive::operator=(const MeshPrimitive& other) {
    if (this != &other) {
        ReleaseGpu();
        vertices = other.vertices;
        baseVertices = other.baseVertices;
        indices = other.indices;
        lodIndices = other.lodIndices;
        lodLevels = other.lodLevels;
        morphTargets = other.morphTargets;
        morphDirty = other.morphDirty;
        boundingBox = other.boundingBox;
        materialIndex = other.materialIndex;
        indexFormat = other.indexFormat;
    }
    return *this;
}

MeshPrimitive::MeshPrimitive(MeshPrimitive&& other) noexcept
    : vertices{std::move(other.vertices)}, baseVertices{std::move(other.baseVertices)},
      indices{std::move(other.indices)}, lodIndices{std::move(other.lodIndices)}, lodLevels{other.lodLevels},
      morphTargets{std::move(other.morphTargets)}, morphDirty{std::exchange(other.morphDirty, false)},
      boundingBox{other.boundingBox}, materialIndex{other.materialIndex}, indexFormat{other.indexFormat},
      gpuVertexBuffer{std::move(other.gpuVertexBuffer)}, gpuIndexBuffer{std::move(other.gpuIndexBuffer)},
      gpuWireframeIndexBuffer{std::move(other.gpuWireframeIndexBuffer)},
      gpuVertexBufferSize{std::exchange(other.gpuVertexBufferSize, 0)},
      gpuIndexBufferSize{std::exchange(other.gpuIndexBufferSize, 0)},
      gpuWireframeIndexBufferSize{std::exchange(other.gpuWireframeIndexBufferSize, 0)},
      wireframeIndexCount{std::exchange(other.wireframeIndexCount, 0)},
      gpuUniformBuffer{std::move(other.gpuUniformBuffer)},
      gpuUniformBufferSize{std::exchange(other.gpuUniformBufferSize, 0)},
      gpuMorphDeltaBuffer{std::move(other.gpuMorphDeltaBuffer)},
      gpuMorphDeltaBufferSize{std::exchange(other.gpuMorphDeltaBufferSize, 0)},
      gpuMorphTargetCount{std::exchange(other.gpuMorphTargetCount, 0)},
      gpuMorphVertexCount{std::exchange(other.gpuMorphVertexCount, 0)}, gpuBindGroup{std::move(other.gpuBindGroup)} {}

MeshPrimitive& MeshPrimitive::operator=(MeshPrimitive&& other) noexcept {
    if (this != &other) {
        ReleaseGpu();
        vertices = std::move(other.vertices);
        baseVertices = std::move(other.baseVertices);
        indices = std::move(other.indices);
        lodIndices = std::move(other.lodIndices);
        lodLevels = other.lodLevels;
        morphTargets = std::move(other.morphTargets);
        morphDirty = std::exchange(other.morphDirty, false);
        boundingBox = other.boundingBox;
        materialIndex = other.materialIndex;
        indexFormat = other.indexFormat;
        gpuVertexBuffer = std::move(other.gpuVertexBuffer);
        gpuIndexBuffer = std::move(other.gpuIndexBuffer);
        gpuWireframeIndexBuffer = std::move(other.gpuWireframeIndexBuffer);
        gpuVertexBufferSize = std::exchange(other.gpuVertexBufferSize, 0);
        gpuIndexBufferSize = std::exchange(other.gpuIndexBufferSize, 0);
        gpuWireframeIndexBufferSize = std::exchange(other.gpuWireframeIndexBufferSize, 0);
        wireframeIndexCount = std::exchange(other.wireframeIndexCount, 0);
        gpuUniformBuffer = std::move(other.gpuUniformBuffer);
        gpuUniformBufferSize = std::exchange(other.gpuUniformBufferSize, 0);
        gpuMorphDeltaBuffer = std::move(other.gpuMorphDeltaBuffer);
        gpuMorphDeltaBufferSize = std::exchange(other.gpuMorphDeltaBufferSize, 0);
        gpuMorphTargetCount = std::exchange(other.gpuMorphTargetCount, 0);
        gpuMorphVertexCount = std::exchange(other.gpuMorphVertexCount, 0);
        gpuBindGroup = std::move(other.gpuBindGroup);
    }
    return *this;
}

MeshPrimitive::~MeshPrimitive() {
    ReleaseGpu();
}

void MeshPrimitive::ReleaseGpu() noexcept {
    gpuBindGroup.Reset();
    ReleaseTrackedGpuBuffer(gpuMorphDeltaBuffer, gpuMorphDeltaBufferSize);
    gpuMorphTargetCount = 0;
    gpuMorphVertexCount = 0;
    ReleaseTrackedGpuBuffer(gpuUniformBuffer, gpuUniformBufferSize);
    ReleaseTrackedGpuBuffer(gpuIndexBuffer, gpuIndexBufferSize);
    ReleaseTrackedGpuBuffer(gpuWireframeIndexBuffer, gpuWireframeIndexBufferSize);
    wireframeIndexCount = 0;
    ReleaseTrackedGpuBuffer(gpuVertexBuffer, gpuVertexBufferSize);
}

void SceneNode::UpdateLocalTransform() noexcept {
    const glm::mat4 tMat{glm::translate(glm::mat4(1.0f), translation)};
    const glm::mat4 rMat{glm::mat4_cast(rotation)};
    const glm::mat4 sMat{glm::scale(glm::mat4(1.0f), scale)};
    localTransform = tMat * rMat * sMat;
}

std::shared_ptr<SceneNode> SceneNode::FindByName(const std::shared_ptr<SceneNode>& root,
                                                 std::string_view targetName) noexcept {
    if (!root) {
        return nullptr;
    }
    if (root->name == targetName) {
        return root;
    }
    for (const auto& child : root->children) {
        if (auto hit{FindByName(child, targetName)}) {
            return hit;
        }
    }
    return nullptr;
}

void SceneNode::AttachChild(const std::shared_ptr<SceneNode>& parent, const std::shared_ptr<SceneNode>& child,
                            Scene* ownerScene) {
    if (!parent || !child || parent == child) {
        return;
    }
    if (ownerScene) {
        ownerScene->DetachNode(child);
    } else if (auto oldParent{child->parent.lock()}) {
        std::erase(oldParent->children, child);
    }
    if (std::find(parent->children.begin(), parent->children.end(), child) == parent->children.end()) {
        parent->children.push_back(child);
    }
    child->parent = parent;
    child->hierarchyDepth = static_cast<uint16_t>(std::min<size_t>(static_cast<size_t>(parent->hierarchyDepth) + 1u,
                                                                   std::numeric_limits<uint16_t>::max()));
    child->MarkDirty(static_cast<uint8_t>(NodeDirtyFlags::All), ownerScene);
}

bool Scene::DetachNode(const std::shared_ptr<SceneNode>& node) {
    if (!node) {
        return false;
    }
    bool removed{false};
    if (auto p{node->parent.lock()}) {
        const auto erased{std::erase(p->children, node)};
        removed = (erased > 0);
        node->parent.reset();
    }
    const auto rootErased{std::erase(rootNodes, node)};
    if (rootErased > 0) {
        removed = true;
    }
    return removed;
}

void SceneNode::ApplyMorphWeights() {
    if (morphWeights.empty())
        return;
    for (auto& prim : GetPrimitives()) {
        if (!prim.morphTargets.empty() && !prim.gpuMorphDeltaBuffer) {
            prim.ApplyMorphTargets(morphWeights);
        }
    }
}

namespace {

constexpr size_t kMaxSceneHierarchyDepth{256u};

[[nodiscard]] glm::mat4 ApplyInheritFlags(const glm::mat4& parentTransform,
                                          const SceneNode::TransformInheritFlags& flags) noexcept {
    if (flags.position && flags.rotation && flags.scale) {
        return parentTransform;
    }
    glm::mat4 out{1.0f};
    if (flags.rotation && flags.scale) {
        out[0] = parentTransform[0];
        out[1] = parentTransform[1];
        out[2] = parentTransform[2];
    } else if (flags.rotation || flags.scale) {
        glm::vec3 c0{parentTransform[0]};
        glm::vec3 c1{parentTransform[1]};
        glm::vec3 c2{parentTransform[2]};
        const float sx{glm::length(c0)};
        const float sy{glm::length(c1)};
        const float sz{glm::length(c2)};
        if (flags.rotation) {
            if (sx > 1e-6f) c0 /= sx;
            if (sy > 1e-6f) c1 /= sy;
            if (sz > 1e-6f) c2 /= sz;
            out[0] = glm::vec4{c0, 0.0f};
            out[1] = glm::vec4{c1, 0.0f};
            out[2] = glm::vec4{c2, 0.0f};
        } else {
            out[0][0] = sx;
            out[1][1] = sy;
            out[2][2] = sz;
        }
    }
    if (flags.position) {
        out[3] = parentTransform[3];
    }
    return out;
}

void RecomputeNodeBounds(SceneNode& node) noexcept {
    node.worldAABB = core::AABB{};
    if (!node.IsZeroScale()) {
        if (node.instanceTransforms.empty()) {
            node.cachedWorldInstanceAABBs.clear();
            for (const auto& prim : node.GetPrimitives()) {
                if (prim.boundingBox.IsValid()) {
                    node.worldAABB.Expand(prim.boundingBox.Transformed(node.worldTransform));
                }
            }
        } else {
            core::AABB localBox{};
            for (const auto& prim : node.GetPrimitives()) {
                if (prim.boundingBox.IsValid()) {
                    localBox.Expand(prim.boundingBox);
                }
            }
            node.cachedWorldInstanceAABBs.resize(node.instanceTransforms.size());
            for (size_t i{0}; i < node.instanceTransforms.size(); ++i) {
                const core::AABB wBox{localBox.IsValid()
                                          ? localBox.Transformed(node.worldTransform * node.instanceTransforms[i])
                                          : core::AABB{}};
                node.cachedWorldInstanceAABBs[i] = wBox;
                if (wBox.IsValid()) {
                    node.worldAABB.Expand(wBox);
                }
            }
        }
    }
    for (const auto& child : node.children) {
        if (child && !child->IsZeroScale()) {
            node.worldAABB.Expand(child->worldAABB);
        }
    }
}

void UpdateTransformsImpl(SceneNode& node, const glm::mat4& parentTransform, size_t depth,
                          std::span<const std::shared_ptr<SceneNode>> allNodes) {
    if (depth > kMaxSceneHierarchyDepth) {
        return;
    }
    glm::mat4 baseParent{parentTransform};
    if (node.attachedJointNodeIndex >= 0 && static_cast<size_t>(node.attachedJointNodeIndex) < allNodes.size()) {
        if (const auto& jointNode{allNodes[static_cast<size_t>(node.attachedJointNodeIndex)]}) {
            baseParent = jointNode->worldTransform;
        }
    }
    const glm::mat4 effParent{ApplyInheritFlags(baseParent, node.inheritFlags)};
    node.worldTransform = effParent * node.localTransform;
    node.dirtyFlags = static_cast<uint8_t>(NodeDirtyFlags::None);
    node.queuedDirty = false;

    for (auto& child : node.children) {
        if (child) {
            UpdateTransformsImpl(*child, node.worldTransform, depth + 1u, allNodes);
        }
    }
    RecomputeNodeBounds(node);
}

void MarkSubtreeDirtyImpl(SceneNode& node, uint8_t flags, Scene* ownerScene, size_t depth) noexcept {
    if (depth > kMaxSceneHierarchyDepth) {
        return;
    }
    node.dirtyFlags |= flags;
    if (ownerScene && !node.queuedDirty) {
        node.queuedDirty = true;
        ownerScene->dirtyNodesScratch_.push_back(&node);
    }
    const uint8_t childFlags{static_cast<uint8_t>(
        (flags & (static_cast<uint8_t>(NodeDirtyFlags::Local) | static_cast<uint8_t>(NodeDirtyFlags::World)))
            ? (static_cast<uint8_t>(NodeDirtyFlags::World) | static_cast<uint8_t>(NodeDirtyFlags::Bounds) |
               static_cast<uint8_t>(NodeDirtyFlags::Spatial))
            : (flags & ~static_cast<uint8_t>(NodeDirtyFlags::Local)))};
    if (childFlags == 0u) {
        return;
    }
    for (const auto& child : node.children) {
        if (child) {
            MarkSubtreeDirtyImpl(*child, childFlags, ownerScene, depth + 1u);
        }
    }
}

} // namespace

void SceneNode::UpdateTransforms(const glm::mat4& parentTransform) {
    UpdateTransformsImpl(*this, parentTransform, 0u, {});
}

void SceneNode::MarkDirty(uint8_t flags, Scene* ownerScene) noexcept {
    MarkSubtreeDirtyImpl(*this, flags, ownerScene, 0u);
}

Scene::~Scene() {
    dirtyNodesScratch_.clear();
    audioEmitters.Clear();
    colliders.Clear();
    for (auto& n : allNodes) {
        if (n) {
            n->children.clear();
            n->parent.reset();
        }
    }
    for (auto& t : gpuTextures) {
        t.view.Reset();
        t.texture.Reset();
        t.sampler = nullptr;
    }
    gpuTextures.clear();
}

void Scene::Update() {
    dirtyNodesScratch_.clear();
    sceneAABB = core::AABB{};
    for (auto& node : rootNodes) {
        if (node) {
            UpdateTransformsImpl(*node, glm::mat4{1.0f}, 0u, allNodes);
            sceneAABB.Expand(node->worldAABB);
        }
    }
    ++transformVersion_;
    ++staticTransformVersion_;
    ++dynamicTransformVersion_;
}

void Scene::UpdateDirty() {
    if (dirtyNodesScratch_.empty()) {
        return;
    }
    bool anyStaticNode{false};
    for (SceneNode* node : dirtyNodesScratch_) {
        if (node && !node->isDynamic) {
            anyStaticNode = true;
            break;
        }
    }
    std::sort(dirtyNodesScratch_.begin(), dirtyNodesScratch_.end(), [](const SceneNode* a, const SceneNode* b) {
        return a->hierarchyDepth < b->hierarchyDepth;
    });

    for (SceneNode* node : dirtyNodesScratch_) {
        if (!node) {
            continue;
        }
        node->queuedDirty = false;
        if ((node->dirtyFlags & static_cast<uint8_t>(NodeDirtyFlags::Local)) != 0u) {
            node->UpdateLocalTransform();
        }
        glm::mat4 baseParent{1.0f};
        if (node->attachedJointNodeIndex >= 0 && static_cast<size_t>(node->attachedJointNodeIndex) < allNodes.size()) {
            if (const auto& jointNode{allNodes[static_cast<size_t>(node->attachedJointNodeIndex)]}) {
                baseParent = jointNode->worldTransform;
            }
        } else if (auto p{node->parent.lock()}) {
            baseParent = p->worldTransform;
        }
        const glm::mat4 effParent{ApplyInheritFlags(baseParent, node->inheritFlags)};
        node->worldTransform = effParent * node->localTransform;
        RecomputeNodeBounds(*node);
        node->dirtyFlags = static_cast<uint8_t>(NodeDirtyFlags::None);
    }

    // Bubble updated bounds upward to root ancestors
    for (auto it{dirtyNodesScratch_.rbegin()}; it != dirtyNodesScratch_.rend(); ++it) {
        SceneNode* cur{*it};
        if (!cur) {
            continue;
        }
        auto p{cur->parent.lock()};
        size_t steps{0};
        while (p && steps <= kMaxSceneHierarchyDepth) {
            RecomputeNodeBounds(*p);
            p = p->parent.lock();
            ++steps;
        }
    }
    dirtyNodesScratch_.clear();

    sceneAABB = core::AABB{};
    for (const auto& root : rootNodes) {
        if (root) {
            sceneAABB.Expand(root->worldAABB);
        }
    }
    ++transformVersion_;
    ++dynamicTransformVersion_;
    if (anyStaticNode) {
        ++staticTransformVersion_;
    }
}

void Scene::UpdateAnimation(float deltaTime) {
    bool anyEvaluated{false};
    if (activeAnimationIndex >= 0 && static_cast<size_t>(activeAnimationIndex) < animations.size()) {
        const auto& anim{animations[activeAnimationIndex]};
        if (anim.duration > 0.0f && std::isfinite(anim.duration)) {
            if (animationPlaying && std::isfinite(deltaTime)) {
                animationTime += std::max(0.0f, deltaTime);
                animationTime = std::fmod(animationTime, anim.duration);
                if (!std::isfinite(animationTime)) {
                    animationTime = 0.0f;
                } else if (animationTime < 0.0f) {
                    animationTime += anim.duration;
                }
            }
            EvaluateAnimation(static_cast<size_t>(activeAnimationIndex), animationTime);
            anyEvaluated = true;
        }
    }

    const float safeDt{(std::isfinite(deltaTime) && deltaTime > 0.0f) ? deltaTime : 0.0f};
    for (auto& st : animators) {
        if (st.currentAnim < 0 || static_cast<size_t>(st.currentAnim) >= animations.size()) {
            continue;
        }
        const float durA{animations[static_cast<size_t>(st.currentAnim)].duration};
        if (durA <= 0.0f || !std::isfinite(durA)) {
            continue;
        }
        const float prevTime{st.time};
        if (st.playing && safeDt > 0.0f) {
            st.time += safeDt * st.speed;
            if (st.loop) {
                st.time = std::fmod(st.time, durA);
                if (st.time < 0.0f) {
                    st.time += durA;
                }
            } else {
                st.time = std::clamp(st.time, 0.0f, durA);
            }
            if (st.onNotify) {
                for (const auto& n : st.notifies) {
                    const bool crossed{
                        (st.time >= prevTime) ? (n.timeSec > prevTime && n.timeSec <= st.time)
                                              : (n.timeSec > prevTime || n.timeSec <= st.time)};
                    if (crossed) {
                        st.onNotify(n.eventName);
                    }
                }
            }
        }

        if (st.nextAnim >= 0 && static_cast<size_t>(st.nextAnim) < animations.size() && st.blendDuration > 1e-5f) {
            const float durB{animations[static_cast<size_t>(st.nextAnim)].duration};
            if (st.playing && safeDt > 0.0f && durB > 0.0f) {
                st.nextTime = std::fmod(st.nextTime + safeDt * st.speed, durB);
            }
            st.blendElapsed += safeDt;
            const float alpha{std::clamp(st.blendElapsed / st.blendDuration, 0.0f, 1.0f)};
            EvaluateAnimationBlend(static_cast<size_t>(st.currentAnim), st.time, static_cast<size_t>(st.nextAnim),
                                   st.nextTime, alpha);
            if (alpha >= 1.0f) {
                st.currentAnim = st.nextAnim;
                st.time = st.nextTime;
                st.nextAnim = -1;
                st.blendElapsed = 0.0f;
                st.blendDuration = 0.0f;
            }
        } else {
            EvaluateAnimation(static_cast<size_t>(st.currentAnim), st.time);
        }
        anyEvaluated = true;
    }

    if (anyEvaluated) {
        Update();
    }
}

void Scene::EvaluateAnimationBlend(size_t animA, float timeA, size_t animB, float timeB, float alpha) {
    if (animA >= animations.size() || animB >= animations.size()) {
        return;
    }
    const float w{std::clamp(alpha, 0.0f, 1.0f)};
    struct NodePose {
        glm::vec3 t{0.0f};
        glm::quat r{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 s{1.0f};
        bool hasT{false};
        bool hasR{false};
        bool hasS{false};
    };
    std::unordered_map<int, NodePose> poseA;
    auto sampleInto = [&](size_t idx, float t, bool blendWithA) {
        const auto& anim{animations[idx]};
        for (const auto& ch : anim.channels) {
            if (ch.samplerIndex >= anim.samplers.size() || ch.targetNodeIndex < 0 ||
                static_cast<size_t>(ch.targetNodeIndex) >= allNodes.size() ||
                !allNodes[static_cast<size_t>(ch.targetNodeIndex)]) {
                continue;
            }
            const auto& sampler{anim.samplers[ch.samplerIndex]};
            auto& targetNode{*allNodes[static_cast<size_t>(ch.targetNodeIndex)]};
            if (ch.path == AnimationPath::Translation) {
                std::array<float, 3> v{targetNode.translation.x, targetNode.translation.y, targetNode.translation.z};
                sampler.Sample(t, 3, ch.path, v);
                const glm::vec3 vec{v[0], v[1], v[2]};
                if (!blendWithA) {
                    poseA[ch.targetNodeIndex].t = vec;
                    poseA[ch.targetNodeIndex].hasT = true;
                } else {
                    const auto it{poseA.find(ch.targetNodeIndex)};
                    targetNode.translation =
                        (it != poseA.end() && it->second.hasT) ? glm::mix(it->second.t, vec, w) : vec;
                }
            } else if (ch.path == AnimationPath::Rotation) {
                std::array<float, 4> v{targetNode.rotation.x, targetNode.rotation.y, targetNode.rotation.z,
                                       targetNode.rotation.w};
                sampler.Sample(t, 4, ch.path, v);
                const glm::quat rawQ{v[3], v[0], v[1], v[2]};
                const glm::quat q{(glm::dot(rawQ, rawQ) > 1e-10f) ? glm::normalize(rawQ)
                                                                  : glm::quat{1.0f, 0.0f, 0.0f, 0.0f}};
                if (!blendWithA) {
                    poseA[ch.targetNodeIndex].r = q;
                    poseA[ch.targetNodeIndex].hasR = true;
                } else {
                    const auto it{poseA.find(ch.targetNodeIndex)};
                    targetNode.rotation =
                        (it != poseA.end() && it->second.hasR) ? glm::slerp(it->second.r, q, w) : q;
                }
            } else if (ch.path == AnimationPath::Scale) {
                std::array<float, 3> v{targetNode.scale.x, targetNode.scale.y, targetNode.scale.z};
                sampler.Sample(t, 3, ch.path, v);
                const glm::vec3 vec{v[0], v[1], v[2]};
                if (!blendWithA) {
                    poseA[ch.targetNodeIndex].s = vec;
                    poseA[ch.targetNodeIndex].hasS = true;
                } else {
                    const auto it{poseA.find(ch.targetNodeIndex)};
                    targetNode.scale = (it != poseA.end() && it->second.hasS) ? glm::mix(it->second.s, vec, w) : vec;
                }
            }
        }
    };

    sampleInto(animA, timeA, false);
    for (const auto& [nodeIdx, p] : poseA) {
        auto& n{*allNodes[static_cast<size_t>(nodeIdx)]};
        if (p.hasT) n.translation = p.t;
        if (p.hasR) n.rotation = p.r;
        if (p.hasS) n.scale = p.s;
    }
    sampleInto(animB, timeB, true);
    for (const auto& ch : animations[animA].channels) {
        if (ch.targetNodeIndex >= 0 && static_cast<size_t>(ch.targetNodeIndex) < allNodes.size() &&
            allNodes[static_cast<size_t>(ch.targetNodeIndex)]) {
            allNodes[static_cast<size_t>(ch.targetNodeIndex)]->UpdateLocalTransform();
        }
    }
    for (const auto& ch : animations[animB].channels) {
        if (ch.targetNodeIndex >= 0 && static_cast<size_t>(ch.targetNodeIndex) < allNodes.size() &&
            allNodes[static_cast<size_t>(ch.targetNodeIndex)]) {
            allNodes[static_cast<size_t>(ch.targetNodeIndex)]->UpdateLocalTransform();
        }
    }
}

size_t Scene::AddAnimator(int initialAnim, bool loop) {
    animators.push_back(AnimatorState{.currentAnim = initialAnim, .loop = loop});
    return animators.size() - 1u;
}

void Scene::CrossfadeAnimator(size_t animatorIdx, int targetAnimIndex, float durationSec) {
    if (animatorIdx >= animators.size() || targetAnimIndex < 0 ||
        static_cast<size_t>(targetAnimIndex) >= animations.size()) {
        return;
    }
    auto& st{animators[animatorIdx]};
    if (st.currentAnim < 0 || durationSec <= 1e-5f) {
        st.currentAnim = targetAnimIndex;
        st.nextAnim = -1;
        st.time = 0.0f;
        st.blendElapsed = 0.0f;
        st.blendDuration = 0.0f;
        return;
    }
    if (st.currentAnim == targetAnimIndex && st.nextAnim < 0) {
        return;
    }
    st.nextAnim = targetAnimIndex;
    st.nextTime = 0.0f;
    st.blendElapsed = 0.0f;
    st.blendDuration = durationSec;
}

void Scene::EvaluateAnimation(size_t animIndex, float time) {
    if (animIndex >= animations.size())
        return;
    const auto& anim{animations[animIndex]};

    for (const auto& channel : anim.channels) {
        if (channel.samplerIndex >= anim.samplers.size())
            continue;
        const auto& sampler{anim.samplers[channel.samplerIndex]};
        if (channel.targetNodeIndex < 0 || static_cast<size_t>(channel.targetNodeIndex) >= allNodes.size())
            continue;
        const auto& targetNode{allNodes[static_cast<size_t>(channel.targetNodeIndex)]};
        if (!targetNode)
            continue;

        switch (channel.path) {
        case AnimationPath::Translation: {
            std::array<float, 3> val{targetNode->translation.x, targetNode->translation.y, targetNode->translation.z};
            sampler.Sample(time, 3, channel.path, val);
            if (std::isfinite(val[0]) && std::isfinite(val[1]) && std::isfinite(val[2])) {
                targetNode->translation = glm::vec3(val[0], val[1], val[2]);
            }
            break;
        }
        case AnimationPath::Rotation: {
            std::array<float, 4> val{targetNode->rotation.x, targetNode->rotation.y, targetNode->rotation.z,
                                     targetNode->rotation.w};
            sampler.Sample(time, 4, channel.path, val);
            if (std::isfinite(val[0]) && std::isfinite(val[1]) && std::isfinite(val[2]) && std::isfinite(val[3])) {
                const glm::quat rawQ(val[3], val[0], val[1], val[2]);
                const float lenSq{glm::dot(rawQ, rawQ)};
                targetNode->rotation = (lenSq > 1e-10f) ? glm::normalize(rawQ) : glm::quat{1.0f, 0.0f, 0.0f, 0.0f};
            }
            break;
        }
        case AnimationPath::Scale: {
            std::array<float, 3> val{targetNode->scale.x, targetNode->scale.y, targetNode->scale.z};
            sampler.Sample(time, 3, channel.path, val);
            if (std::isfinite(val[0]) && std::isfinite(val[1]) && std::isfinite(val[2])) {
                targetNode->scale = glm::vec3(val[0], val[1], val[2]);
            }
            break;
        }
        case AnimationPath::Weights: {
            size_t count{targetNode->morphWeights.size()};
            if (count == 0 && targetNode->mesh) {
                for (const auto& p : targetNode->mesh->primitives) {
                    count = std::max(count, p.morphTargets.size());
                }
                if (count > 0) {
                    targetNode->morphWeights.resize(count, 0.0f);
                }
            }
            if (count > 0 && !sampler.timestamps.empty()) {
                const size_t keyFactor = (sampler.interpolation == AnimationInterpolation::CubicSpline) ? 3u : 1u;
                const size_t denom{sampler.timestamps.size() * keyFactor};
                const size_t samplerStride = (denom > 0 && (sampler.keyframeValues.size() % denom) == 0)
                                                 ? (sampler.keyframeValues.size() / denom)
                                                 : count;
                if (samplerStride > 0) {
                    if (samplerStride == targetNode->morphWeights.size()) {
                        sampler.Sample(time, samplerStride, channel.path, targetNode->morphWeights);
                    } else {
                        std::vector<float> tmpWeights(samplerStride, 0.0f);
                        sampler.Sample(time, samplerStride, channel.path, tmpWeights);
                        const size_t copyN{std::min(samplerStride, targetNode->morphWeights.size())};
                        std::copy_n(tmpWeights.data(), copyN, targetNode->morphWeights.data());
                    }
                    targetNode->ApplyMorphWeights();
                }
            }
            break;
        }
        }
        targetNode->UpdateLocalTransform();
    }
}

void Scene::SetAnimation(int index) noexcept {
    if (index >= 0 && static_cast<size_t>(index) < animations.size()) {
        activeAnimationIndex = index;
        animationTime = 0.0f;
        animationPlaying = true;
        EvaluateAnimation(static_cast<size_t>(activeAnimationIndex), 0.0f);
    } else {
        activeAnimationIndex = -1;
    }
}

Skin::Skin(const Skin& other)
    : name{other.name}, inverseBindMatrices{other.inverseBindMatrices},
      skeletonRootNodeIndex{other.skeletonRootNodeIndex}, joints{other.joints}, gpuJointBuffer{}, gpuJointBufferSize{0},
      gpuBindGroup{}, primaryGpuNode{nullptr}, gpuDevice_{nullptr}, gpuBindGroupLayout_{} {}

Skin& Skin::operator=(const Skin& other) {
    if (this != &other) {
        ReleaseGpu();
        name = other.name;
        inverseBindMatrices = other.inverseBindMatrices;
        skeletonRootNodeIndex = other.skeletonRootNodeIndex;
        joints = other.joints;
        gpuJointBufferSize = 0;
        cachedJointMatrices.clear();
        cachedFrameId = 0;
        cachedUploadedFrameId = 0;
        cachedMeshNode = nullptr;
        cachedJointCount = 0;
        primaryGpuNode = nullptr;
    }
    return *this;
}

Skin::Skin(Skin&& other) noexcept
    : name{std::move(other.name)}, inverseBindMatrices{std::move(other.inverseBindMatrices)},
      skeletonRootNodeIndex{std::exchange(other.skeletonRootNodeIndex, -1)}, joints{std::move(other.joints)},
      gpuJointBuffer{std::move(other.gpuJointBuffer)}, gpuJointBufferSize{std::exchange(other.gpuJointBufferSize, 0)},
      gpuBindGroup{std::move(other.gpuBindGroup)}, cachedJointMatrices{std::move(other.cachedJointMatrices)},
      cachedFrameId{std::exchange(other.cachedFrameId, 0)},
      cachedUploadedFrameId{std::exchange(other.cachedUploadedFrameId, 0)},
      cachedMeshNode{std::exchange(other.cachedMeshNode, nullptr)},
      cachedJointCount{std::exchange(other.cachedJointCount, 0)},
      primaryGpuNode{std::exchange(other.primaryGpuNode, nullptr)},
      extraNodeGpuBindings_{std::move(other.extraNodeGpuBindings_)},
      gpuDevice_{std::exchange(other.gpuDevice_, nullptr)},
      gpuBindGroupLayout_{std::exchange(other.gpuBindGroupLayout_, rhi::BindGroupLayoutHandle{})} {
    other.extraNodeGpuBindings_.clear();
}

Skin& Skin::operator=(Skin&& other) noexcept {
    if (this != &other) {
        ReleaseGpu();
        name = std::move(other.name);
        inverseBindMatrices = std::move(other.inverseBindMatrices);
        skeletonRootNodeIndex = std::exchange(other.skeletonRootNodeIndex, -1);
        joints = std::move(other.joints);
        gpuJointBuffer = std::move(other.gpuJointBuffer);
        gpuJointBufferSize = std::exchange(other.gpuJointBufferSize, 0);
        gpuBindGroup = std::move(other.gpuBindGroup);
        cachedJointMatrices = std::move(other.cachedJointMatrices);
        cachedFrameId = std::exchange(other.cachedFrameId, 0);
        cachedUploadedFrameId = std::exchange(other.cachedUploadedFrameId, 0);
        cachedMeshNode = std::exchange(other.cachedMeshNode, nullptr);
        cachedJointCount = std::exchange(other.cachedJointCount, 0);
        primaryGpuNode = std::exchange(other.primaryGpuNode, nullptr);
        extraNodeGpuBindings_ = std::move(other.extraNodeGpuBindings_);
        other.extraNodeGpuBindings_.clear();
        gpuDevice_ = std::exchange(other.gpuDevice_, nullptr);
        gpuBindGroupLayout_ = std::exchange(other.gpuBindGroupLayout_, rhi::BindGroupLayoutHandle{});
    }
    return *this;
}

Skin::~Skin() {
    ReleaseGpu();
}

void Skin::ReleaseGpu() noexcept {
    gpuBindGroup.Reset();
    ReleaseTrackedGpuBuffer(gpuJointBuffer, gpuJointBufferSize);
    for (auto& [nodePtr, slot] : extraNodeGpuBindings_) {
        slot.bindGroup.Reset();
        ReleaseTrackedGpuBuffer(slot.jointBuffer, slot.jointBufferSize);
    }
    extraNodeGpuBindings_.clear();
    primaryGpuNode = nullptr;
    cachedFrameId = 0;
    cachedUploadedFrameId = 0;
    cachedMeshNode = nullptr;
    gpuDevice_ = nullptr;
    gpuBindGroupLayout_ = nullptr;
}

void Skin::ResolveNodeGpuBinding(const SceneNode* meshNode, uint64_t frameId, rhi::BufferHandle& outBuffer,
                                 rhi::BindGroupHandle& outBindGroup, bool& outNeedsUpload) const noexcept {
    outBuffer = nullptr;
    outBindGroup = nullptr;
    outNeedsUpload = false;
    if (joints.empty() || !gpuJointBuffer || !gpuBindGroup) {
        return;
    }
    if (!meshNode || primaryGpuNode == nullptr || primaryGpuNode == meshNode) {
        if (meshNode) {
            primaryGpuNode = meshNode;
        }
        outBuffer = gpuJointBuffer.Get();
        outBindGroup = gpuBindGroup.Get();
        outNeedsUpload = (frameId == 0 || cachedUploadedFrameId != frameId);
        return;
    }

    auto it{extraNodeGpuBindings_.find(meshNode)};
    if (it == extraNodeGpuBindings_.end() && gpuDevice_ && gpuDevice_->IsValid() && gpuBindGroupLayout_) {
        const size_t jointCount{std::max<size_t>(1, joints.size())};
        const uint64_t bufSize{static_cast<uint64_t>(jointCount) * sizeof(glm::mat4)};
        auto bufRes = gpuDevice_->CreateBuffer({
            .label = "SkinNodeJointMatrices_SSBO",
            .size = bufSize,
            .usage = rhi::BufferUsage::Storage | rhi::BufferUsage::CopyDst,
        });
        if (bufRes) {
            core::MemoryTracker::Instance().TrackBufferAlloc(bufSize);
            const std::array<rhi::BindGroupEntry, 1> bgEntries{
                rhi::BindGroupEntry::Buffer(0, bufRes->Get(), 0, bufSize),
            };
            auto bgRes = gpuDevice_->CreateBindGroup({
                .label = "SkinNodeStorage_BindGroup",
                .layout = gpuBindGroupLayout_,
                .entries = bgEntries,
            });
            if (bgRes) {
                it = extraNodeGpuBindings_
                         .emplace(meshNode, NodeGpuBinding{.jointBuffer = std::move(*bufRes),
                                                           .jointBufferSize = bufSize,
                                                           .bindGroup = std::move(*bgRes),
                                                           .uploadedFrameId = 0})
                         .first;
            } else {
                uint64_t freeSize{bufSize};
                ReleaseTrackedGpuBuffer(*bufRes, freeSize);
            }
        }
    }

    if (it != extraNodeGpuBindings_.end() && it->second.jointBuffer && it->second.bindGroup) {
        outBuffer = it->second.jointBuffer.Get();
        outBindGroup = it->second.bindGroup.Get();
        outNeedsUpload = (frameId == 0 || it->second.uploadedFrameId != frameId);
    }
}

void Skin::MarkNodeGpuUploaded(uint64_t frameId, const SceneNode* meshNode) const noexcept {
    if (!meshNode || primaryGpuNode == meshNode) {
        cachedUploadedFrameId = frameId;
        cachedMeshNode = meshNode;
        return;
    }
    if (auto it{extraNodeGpuBindings_.find(meshNode)}; it != extraNodeGpuBindings_.end()) {
        it->second.uploadedFrameId = frameId;
    }
}

uint32_t Skin::ComputeJointMatrices(const glm::mat4& meshNodeWorldTransform,
                                    std::span<const std::shared_ptr<SceneNode>> allNodes,
                                    std::span<glm::mat4> outJointMatrices) const noexcept {
    const uint32_t count =
        std::min(static_cast<uint32_t>(joints.size()), static_cast<uint32_t>(outJointMatrices.size()));
    const glm::mat4 invWorld{glm::inverse(meshNodeWorldTransform)};
    for (uint32_t j{0}; j < count; ++j) {
        const int jointNodeIdx{joints[j]};
        glm::mat4 jointWorld{1.0f};
        if (jointNodeIdx >= 0 && static_cast<size_t>(jointNodeIdx) < allNodes.size()) {
            if (const auto& jointNode = allNodes[static_cast<size_t>(jointNodeIdx)]) {
                jointWorld = jointNode->worldTransform;
            }
        }
        const glm::mat4 ibm{(j < inverseBindMatrices.size()) ? inverseBindMatrices[j] : glm::mat4{1.0f}};
        outJointMatrices[j] = invWorld * jointWorld * ibm;
    }
    return count;
}

std::span<const glm::mat4>
Skin::GetOrComputeJointMatrices(uint64_t frameId, const SceneNode* meshNode, const glm::mat4& meshNodeWorldTransform,
                                std::span<const std::shared_ptr<SceneNode>> allNodes) const noexcept {
    if (frameId != 0 && cachedFrameId == frameId && cachedMeshNode == meshNode && !cachedJointMatrices.empty()) {
        return std::span<const glm::mat4>{cachedJointMatrices.data(), cachedJointCount};
    }
    const size_t count{std::max<size_t>(1, joints.size())};
    if (cachedJointMatrices.size() < count) {
        cachedJointMatrices.resize(count, glm::mat4{1.0f});
    }
    cachedJointCount = ComputeJointMatrices(meshNodeWorldTransform, allNodes, cachedJointMatrices);
    cachedFrameId = frameId;
    cachedMeshNode = meshNode;
    return std::span<const glm::mat4>{cachedJointMatrices.data(), cachedJointCount};
}

} // namespace bgl::scene
