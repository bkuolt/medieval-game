/**
 * @file Entity.cpp
 * @brief Implementation of bgl::Entity and Engine::CreateEntity / FindEntity.
 */
#include "bgl/Entity.hpp"
#include "bgl/Engine.hpp"
#include "engine/EngineImpl.hpp"
#include "engine/EntityOps.hpp"
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace bgl {

struct Entity::Impl {
    std::weak_ptr<scene::SceneNode> node{};
    std::weak_ptr<scene::Scene> scene{};
};

namespace {

[[nodiscard]] bool IsFiniteVec3(const glm::vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

template <typename Fn>
void WithNodeAndScene(const std::shared_ptr<Entity::Impl>& impl, Fn&& fn) {
    if (!impl) {
        return;
    }
    auto node = impl->node.lock();
    auto scene = impl->scene.lock();
    if (!node || !scene) {
        return;
    }
    fn(*node, *scene);
}

void CommitTransform(scene::SceneNode& node, scene::Scene& scene) {
    node.MarkDirty(static_cast<uint8_t>(scene::NodeDirtyFlags::All), &scene);
    scene.UpdateDirty();
}

std::shared_ptr<Entity::Impl> MakeEntityImpl(const std::shared_ptr<scene::SceneNode>& node,
                                             const std::shared_ptr<scene::Scene>& scene) {
    auto impl = std::make_shared<Entity::Impl>();
    impl->node = node;
    impl->scene = scene;
    return impl;
}

} // namespace

bool Entity::IsValid() const noexcept {
    return impl_ && !impl_->node.expired() && !impl_->scene.expired();
}

bool Entity::operator==(const Entity& other) const noexcept {
    const auto nodeA = impl_ ? impl_->node.lock() : nullptr;
    const auto nodeB = other.impl_ ? other.impl_->node.lock() : nullptr;
    const auto sceneA = impl_ ? impl_->scene.lock() : nullptr;
    const auto sceneB = other.impl_ ? other.impl_->scene.lock() : nullptr;
    const bool validA = (nodeA != nullptr && sceneA != nullptr);
    const bool validB = (nodeB != nullptr && sceneB != nullptr);
    if (!validA && !validB) {
        return true;
    }
    return validA && validB && nodeA == nodeB && sceneA == sceneB;
}

std::string Entity::Name() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            return n->name;
        }
    }
    return {};
}

void Entity::SetPosition(const glm::vec3& position) {
    if (!IsFiniteVec3(position)) {
        return;
    }
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene& scene) {
        node.translation = position;
        CommitTransform(node, scene);
    });
}

glm::vec3 Entity::Position() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            return n->translation;
        }
    }
    return glm::vec3{0.0f};
}

void Entity::SetRotationEuler(const glm::vec3& degrees) {
    if (!IsFiniteVec3(degrees)) {
        return;
    }
    SetRotation(glm::quat(glm::radians(degrees)));
}

void Entity::SetRotation(const glm::quat& rotation) {
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene& scene) {
        const float lenSq = glm::dot(rotation, rotation);
        node.rotation =
            (std::isfinite(lenSq) && lenSq > 1e-8f) ? glm::normalize(rotation) : glm::quat{1.0f, 0.0f, 0.0f, 0.0f};
        CommitTransform(node, scene);
    });
}

glm::quat Entity::Rotation() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            return n->rotation;
        }
    }
    return glm::quat{1.0f, 0.0f, 0.0f, 0.0f};
}

void Entity::SetScale(const glm::vec3& scale) {
    if (!IsFiniteVec3(scale)) {
        return;
    }
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene& scene) {
        node.scale = scale;
        CommitTransform(node, scene);
    });
}

glm::vec3 Entity::Scale() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            return n->scale;
        }
    }
    return glm::vec3{1.0f};
}

void Entity::SetParent(const Entity& parent) {
    WithNodeAndScene(impl_, [&](scene::SceneNode& child, scene::Scene& scene) {
        scene::SceneNode* parentPtr = nullptr;
        if (parent.impl_) {
            auto parentScene = parent.impl_->scene.lock();
            auto parentNode = parent.impl_->node.lock();
            if (!parentScene || !parentNode || parentScene.get() != &scene) {
                return;
            }
            parentPtr = parentNode.get();
        }
        engine::Reparent(scene, child, parentPtr);
    });
}

void Entity::AddLight(const LightDesc& desc) {
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene& scene) {
        scene::PunctualLight light{};
        light.name = node.name;
        light.type = static_cast<scene::LightType>(desc.type);
        light.color = IsFiniteVec3(desc.color) ? glm::max(desc.color, glm::vec3{0.0f}) : glm::vec3{1.0f};
        light.intensity = std::isfinite(desc.intensity) ? std::max(desc.intensity, 0.0f) : 1.0f;
        light.range = (std::isfinite(desc.range) && desc.range >= 0.0f) ? desc.range : 0.0f;
        light.innerConeAngle = std::isfinite(desc.innerConeAngle) ? std::clamp(desc.innerConeAngle, 0.0f, 1.57f) : 0.0f;
        light.outerConeAngle = std::isfinite(desc.outerConeAngle)
                                   ? std::clamp(desc.outerConeAngle, light.innerConeAngle, 1.5707f)
                                   : 0.7854f;
        engine::AttachLight(scene, node, light);
    });
}

void Entity::SetVisible(bool visible) {
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene&) { node.visible = visible; });
}

bool Entity::IsVisible() const noexcept {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            return n->visible;
        }
    }
    return false;
}

void Entity::SetLayerMask(uint32_t mask) {
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene&) { node.layerMask = mask; });
}

uint32_t Entity::LayerMask() const noexcept {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            return n->layerMask;
        }
    }
    return 0u;
}

glm::vec3 Entity::WorldPosition() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            return glm::vec3{n->worldTransform[3]};
        }
    }
    return glm::vec3{0.0f};
}

void Entity::SetWorldPosition(const glm::vec3& worldPos) {
    if (!IsFiniteVec3(worldPos)) {
        return;
    }
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene& scene) {
        if (auto p = node.parent.lock()) {
            const float det{glm::determinant(p->worldTransform)};
            if (std::isfinite(det) && std::abs(det) > 1e-10f) {
                node.translation = glm::vec3{glm::inverse(p->worldTransform) * glm::vec4{worldPos, 1.0f}};
            } else {
                node.translation = worldPos;
            }
        } else {
            node.translation = worldPos;
        }
        CommitTransform(node, scene);
    });
}

glm::vec3 Entity::Forward() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            const glm::vec3 d{-glm::vec3{n->worldTransform[2]}};
            const float len{glm::length(d)};
            return (len > 1e-6f) ? (d / len) : glm::vec3{0.0f, 0.0f, -1.0f};
        }
    }
    return glm::vec3{0.0f, 0.0f, -1.0f};
}

glm::vec3 Entity::Right() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            const glm::vec3 d{glm::vec3{n->worldTransform[0]}};
            const float len{glm::length(d)};
            return (len > 1e-6f) ? (d / len) : glm::vec3{1.0f, 0.0f, 0.0f};
        }
    }
    return glm::vec3{1.0f, 0.0f, 0.0f};
}

glm::vec3 Entity::Up() const {
    if (impl_ && !impl_->scene.expired()) {
        if (auto n = impl_->node.lock()) {
            const glm::vec3 d{glm::vec3{n->worldTransform[1]}};
            const float len{glm::length(d)};
            return (len > 1e-6f) ? (d / len) : glm::vec3{0.0f, 1.0f, 0.0f};
        }
    }
    return glm::vec3{0.0f, 1.0f, 0.0f};
}

void Entity::LookAt(const glm::vec3& worldTarget, const glm::vec3& up) {
    if (!IsFiniteVec3(worldTarget) || !IsFiniteVec3(up)) {
        return;
    }
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene& scene) {
        const glm::vec3 pos{glm::vec3{node.worldTransform[3]}};
        const glm::vec3 delta{worldTarget - pos};
        if (glm::dot(delta, delta) <= 1e-10f) {
            return;
        }
        const glm::vec3 fwd{glm::normalize(delta)};
        const glm::vec3 safeUp{(glm::dot(up, up) > 1e-8f) ? glm::normalize(up) : glm::vec3{0.0f, 1.0f, 0.0f}};
        glm::vec3 right{glm::cross(fwd, safeUp)};
        if (glm::dot(right, right) <= 1e-8f) {
            right = glm::cross(fwd, glm::vec3{0.0f, 0.0f, -1.0f});
        }
        right = glm::normalize(right);
        const glm::vec3 orthoUp{glm::cross(right, fwd)};
        const glm::mat3 worldRotMat{right, orthoUp, -fwd};
        glm::quat worldQ{glm::quat_cast(worldRotMat)};
        if (auto p = node.parent.lock()) {
            glm::vec3 parentCols[3]{glm::vec3{p->worldTransform[0]}, glm::vec3{p->worldTransform[1]},
                                    glm::vec3{p->worldTransform[2]}};
            for (int i{0}; i < 3; ++i) {
                const float l{glm::length(parentCols[i])};
                if (l > 1e-6f) parentCols[i] /= l;
            }
            const glm::quat parentQ{glm::quat_cast(glm::mat3{parentCols[0], parentCols[1], parentCols[2]})};
            node.rotation = glm::normalize(glm::inverse(parentQ) * worldQ);
        } else {
            node.rotation = glm::normalize(worldQ);
        }
        CommitTransform(node, scene);
    });
}

Entity Entity::FindChild(std::string_view name, bool recursive) const {
    if (!impl_) {
        return {};
    }
    auto node = impl_->node.lock();
    auto scene = impl_->scene.lock();
    if (!node || !scene) {
        return {};
    }
    std::vector<std::shared_ptr<scene::SceneNode>> stack;
    for (auto it = node->children.rbegin(); it != node->children.rend(); ++it) {
        if (*it) stack.push_back(*it);
    }
    while (!stack.empty()) {
        auto cur = std::move(stack.back());
        stack.pop_back();
        if (cur->name == name) {
            Entity e;
            e.impl_ = MakeEntityImpl(cur, scene);
            return e;
        }
        if (recursive) {
            for (auto it = cur->children.rbegin(); it != cur->children.rend(); ++it) {
                if (*it) stack.push_back(*it);
            }
        }
    }
    return {};
}

void Entity::AddAudioEmitter(std::string_view soundId, std::string_view filePath, bool loop, float volume,
                             bool autoPlay) {
    WithNodeAndScene(impl_, [&](scene::SceneNode& node, scene::Scene& scene) {
        scene.audioEmitters.EmplaceOrReplace(node.nodeIndex, scene::AudioEmitterComponent{
                                                                 .soundId = std::string{soundId},
                                                                 .filePath = std::string{filePath},
                                                                 .loop = loop,
                                                                 .volume = volume,
                                                                 .pitch = 1.0f,
                                                                 .autoPlay = autoPlay,
                                                                 .started = false,
                                                             });
    });
}

Entity Engine::CreateEntity(std::string_view name) {
    auto scene = impl_->GetScene();
    if (!scene) {
        auto emptyScene = std::make_shared<scene::Scene>();
        impl_->ActivateScene(emptyScene, "Scene");
        scene = impl_->GetScene();
    }
    Entity e;
    e.impl_ = MakeEntityImpl(engine::AddNode(*scene, name), scene);
    return e;
}

Entity Engine::FindEntity(std::string_view name) {
    const auto& scene = impl_->GetScene();
    if (!scene) {
        return {};
    }
    for (const auto& node : scene->allNodes) {
        if (node && node->name == name) {
            Entity e;
            e.impl_ = MakeEntityImpl(node, scene);
            return e;
        }
    }
    return {};
}

} // namespace bgl
