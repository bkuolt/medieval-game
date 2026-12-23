/**
 * @file SubtreeAnimator.cpp
 * @brief Implementation of bgl::scene::SubtreeAnimator per-instance skeletal playback and LOD throttling.
 */
#include "scene/SubtreeAnimator.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bgl::scene {

namespace {

[[nodiscard]] const Animation* FindClipByName(const Scene& src, std::string_view clipName) noexcept {
    if (clipName.empty() || src.animations.empty()) {
        return nullptr;
    }
    for (const auto& anim : src.animations) {
        if (anim.name == clipName) {
            return &anim;
        }
    }
    return &src.animations.front();
}

} // namespace

uint32_t SubtreeAnimator::RegisterActor(const PrefabEntry* sourcePrefab, const InstantiatedPrefab& instance,
                                        const Scene& scene, float initialPhaseOffsetSec) {
    const uint32_t id{nextActorId_++};
    RegisterActorWithId(id, sourcePrefab, instance, scene, initialPhaseOffsetSec);
    return id;
}

void SubtreeAnimator::RegisterActorWithId(uint32_t actorId, const PrefabEntry* sourcePrefab,
                                          const InstantiatedPrefab& instance, const Scene& scene,
                                          float initialPhaseOffsetSec) {
    ActorState state{};
    state.sourcePrefab = sourcePrefab;
    state.instance = instance;
    state.animTime = std::max(0.0f, initialPhaseOffsetSec);
    state.evalAccum = 1.0f;
    if (state.instance.rootNode) {
        state.instance.rootNode->isDynamic = true;
    }
    state.restPoses.reserve(state.instance.sourceToTargetNodeIndex.size());
    for (const auto& [srcIdx, dstIdx] : state.instance.sourceToTargetNodeIndex) {
        (void)srcIdx;
        if (dstIdx >= 0 && static_cast<size_t>(dstIdx) < scene.allNodes.size() &&
            scene.allNodes[static_cast<size_t>(dstIdx)]) {
            const auto& n{scene.allNodes[static_cast<size_t>(dstIdx)]};
            state.restPoses.push_back(RestNodePose{
                .targetNodeIndex = dstIdx,
                .translation = n->translation,
                .rotation = n->rotation,
                .scale = n->scale,
            });
        }
    }
    actors_.insert_or_assign(actorId, std::move(state));
}

void SubtreeAnimator::UnregisterActor(uint32_t actorId) {
    actors_.erase(actorId);
}

void SubtreeAnimator::Clear() noexcept {
    actors_.clear();
    scratchPrevPose_.clear();
}

void SubtreeAnimator::PlayClip(uint32_t actorId, std::string_view clipName, float crossfadeSec, float speed) {
    auto it{actors_.find(actorId)};
    if (it == actors_.end()) {
        return;
    }
    ActorState& st{it->second};
    st.speed = (std::isfinite(speed) && speed >= 0.0f) ? speed : 1.0f;
    if (st.activeClip == clipName) {
        return;
    }
    if (!st.activeClip.empty() && crossfadeSec > 1e-4f) {
        st.prevClip = std::move(st.activeClip);
        st.prevAnimTime = st.animTime;
        st.blendDuration = crossfadeSec;
        st.blendElapsed = 0.0f;
    } else {
        st.prevClip.clear();
        st.blendDuration = 0.0f;
        st.blendElapsed = 0.0f;
    }
    st.activeClip = std::string{clipName};
    st.animTime = 0.0f;
    st.evalAccum = 1.0f;
}

std::string_view SubtreeAnimator::ActiveClipName(uint32_t actorId) const noexcept {
    const auto it{actors_.find(actorId)};
    return (it != actors_.end()) ? std::string_view{it->second.activeClip} : std::string_view{};
}

void SubtreeAnimator::SampleClipIntoNodes(const ActorState& actor, std::string_view clipName, float timeSec,
                                          Scene& scene) const {
    if (!actor.sourcePrefab || !actor.sourcePrefab->sourceScene) {
        return;
    }
    const Animation* anim{FindClipByName(*actor.sourcePrefab->sourceScene, clipName)};
    if (!anim) {
        return;
    }
    const float t{(anim->duration > 1e-4f) ? std::fmod(std::max(0.0f, timeSec), anim->duration) : 0.0f};
    for (const auto& ch : anim->channels) {
        if (ch.samplerIndex >= anim->samplers.size()) {
            continue;
        }
        const auto dstIt{actor.instance.sourceToTargetNodeIndex.find(ch.targetNodeIndex)};
        if (dstIt == actor.instance.sourceToTargetNodeIndex.end()) {
            continue;
        }
        const int targetIdx{dstIt->second};
        if (targetIdx < 0 || static_cast<size_t>(targetIdx) >= scene.allNodes.size()) {
            continue;
        }
        auto& targetNode{scene.allNodes[static_cast<size_t>(targetIdx)]};
        if (!targetNode) {
            continue;
        }
        const auto& sampler{anim->samplers[ch.samplerIndex]};
        switch (ch.path) {
        case AnimationPath::Translation: {
            std::array<float, 3> v{targetNode->translation.x, targetNode->translation.y, targetNode->translation.z};
            sampler.Sample(t, 3, ch.path, v);
            if (std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2])) {
                targetNode->translation = {v[0], v[1], v[2]};
            }
            break;
        }
        case AnimationPath::Rotation: {
            std::array<float, 4> v{targetNode->rotation.x, targetNode->rotation.y, targetNode->rotation.z,
                                   targetNode->rotation.w};
            sampler.Sample(t, 4, ch.path, v);
            if (std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) && std::isfinite(v[3])) {
                const glm::quat rawQ{v[3], v[0], v[1], v[2]};
                const float lenSq{glm::dot(rawQ, rawQ)};
                targetNode->rotation = (lenSq > 1e-10f) ? glm::normalize(rawQ) : glm::quat{1.0f, 0.0f, 0.0f, 0.0f};
            }
            break;
        }
        case AnimationPath::Scale: {
            std::array<float, 3> v{targetNode->scale.x, targetNode->scale.y, targetNode->scale.z};
            sampler.Sample(t, 3, ch.path, v);
            if (std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2])) {
                targetNode->scale = {v[0], v[1], v[2]};
            }
            break;
        }
        case AnimationPath::Weights:
            break;
        }
    }
}

bool SubtreeAnimator::UpdateActor(uint32_t actorId, float dt, Scene& scene, const glm::vec3& worldPos,
                                  const AnimationLodPolicy& lod, const glm::vec3* camPos,
                                  const core::Frustum* frustum) {
    auto it{actors_.find(actorId)};
    if (it == actors_.end()) {
        return false;
    }
    ActorState& actor{it->second};
    const float safeDt{std::max(0.0f, dt) * actor.speed};
    actor.animTime += safeDt;
    if (!actor.prevClip.empty()) {
        actor.prevAnimTime += safeDt;
        actor.blendElapsed += std::max(0.0f, dt);
        if (actor.blendElapsed >= actor.blendDuration) {
            actor.prevClip.clear();
        }
    }

    if (frustum && lod.cullRadiusM > 0.0f) {
        const core::AABB cullBox{
            .minBound = worldPos - glm::vec3{lod.cullRadiusM},
            .maxBound = worldPos + glm::vec3{lod.cullRadiusM},
        };
        if (!frustum->IntersectsAABB(cullBox)) {
            return false;
        }
    }

    float minInterval{0.0f};
    if (camPos) {
        const float dist{glm::distance(worldPos, *camPos)};
        if (lod.maxAnimDistM > 0.0f && dist > lod.maxAnimDistM) {
            return false;
        }
        if (dist > lod.midRateDistM) {
            minInterval = lod.farIntervalSec;
        } else if (dist > lod.fullRateDistM) {
            minInterval = 0.033f;
        }
    }

    actor.evalAccum += std::max(0.0f, dt);
    if (minInterval > 0.0f && actor.evalAccum < minInterval) {
        return false;
    }
    actor.evalAccum = 0.0f;

    if (!actor.sourcePrefab || !actor.sourcePrefab->sourceScene || actor.activeClip.empty()) {
        return false;
    }

    auto restoreRest = [&]() {
        for (const auto& rp : actor.restPoses) {
            if (rp.targetNodeIndex >= 0 && static_cast<size_t>(rp.targetNodeIndex) < scene.allNodes.size() &&
                scene.allNodes[static_cast<size_t>(rp.targetNodeIndex)]) {
                auto& n{*scene.allNodes[static_cast<size_t>(rp.targetNodeIndex)]};
                n.translation = rp.translation;
                n.rotation = rp.rotation;
                n.scale = rp.scale;
            }
        }
    };

    const bool blending{!actor.prevClip.empty() && actor.blendDuration > 1e-4f && actor.blendElapsed < actor.blendDuration};
    if (blending) {
        restoreRest();
        SampleClipIntoNodes(actor, actor.prevClip, actor.prevAnimTime, scene);
        scratchPrevPose_.resize(actor.restPoses.size());
        for (size_t i{0}; i < actor.restPoses.size(); ++i) {
            const int idx{actor.restPoses[i].targetNodeIndex};
            if (idx >= 0 && static_cast<size_t>(idx) < scene.allNodes.size() &&
                scene.allNodes[static_cast<size_t>(idx)]) {
                const auto& n{*scene.allNodes[static_cast<size_t>(idx)]};
                scratchPrevPose_[i] = RestNodePose{idx, n.translation, n.rotation, n.scale};
            } else {
                scratchPrevPose_[i] = actor.restPoses[i];
            }
        }
        restoreRest();
        SampleClipIntoNodes(actor, actor.activeClip, actor.animTime, scene);
        const float w{std::clamp(actor.blendElapsed / actor.blendDuration, 0.0f, 1.0f)};
        for (const auto& prevPose : scratchPrevPose_) {
            if (prevPose.targetNodeIndex >= 0 && static_cast<size_t>(prevPose.targetNodeIndex) < scene.allNodes.size() &&
                scene.allNodes[static_cast<size_t>(prevPose.targetNodeIndex)]) {
                auto& n{*scene.allNodes[static_cast<size_t>(prevPose.targetNodeIndex)]};
                n.translation = glm::mix(prevPose.translation, n.translation, w);
                n.rotation = glm::slerp(prevPose.rotation, n.rotation, w);
                n.scale = glm::mix(prevPose.scale, n.scale, w);
            }
        }
    } else {
        restoreRest();
        SampleClipIntoNodes(actor, actor.activeClip, actor.animTime, scene);
    }

    for (const auto& rp : actor.restPoses) {
        if (rp.targetNodeIndex >= 0 && static_cast<size_t>(rp.targetNodeIndex) < scene.allNodes.size() &&
            scene.allNodes[static_cast<size_t>(rp.targetNodeIndex)]) {
            scene.allNodes[static_cast<size_t>(rp.targetNodeIndex)]->UpdateLocalTransform();
        }
    }
    if (actor.instance.rootNode) {
        actor.instance.rootNode->UpdateTransforms(glm::mat4{1.0f});
    }
    return true;
}

void SubtreeAnimator::AttachPropToSocket(Scene& scene, const std::shared_ptr<SceneNode>& socketNode,
                                         const std::shared_ptr<SceneNode>& propRoot, const glm::vec3& localOffset) {
    if (!socketNode || !propRoot) {
        return;
    }
    SceneNode::AttachChild(socketNode, propRoot, &scene);
    propRoot->translation = localOffset;
    propRoot->UpdateLocalTransform();
}

} // namespace bgl::scene
