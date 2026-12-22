/**
 * @file EntityOps.cpp
 * @brief Pure CPU scene-graph operations for node creation, reparenting, and light attachment.
 */
#include "engine/EntityOps.hpp"
#include <algorithm>
#include <unordered_set>

namespace bgl::engine {

namespace {

void DetachFromTree(scene::Scene& scene, const scene::SceneNode* target) {
    auto eraseMatch = [target](std::vector<std::shared_ptr<scene::SceneNode>>& list) {
        std::erase_if(list, [target](const std::shared_ptr<scene::SceneNode>& n) { return n.get() == target; });
    };
    eraseMatch(scene.rootNodes);
    for (auto& candidate : scene.allNodes) {
        if (candidate) {
            eraseMatch(candidate->children);
        }
    }
}

void UpdateSubtreeDepth(scene::SceneNode& node, uint16_t depth, size_t guard = 0) noexcept {
    if (guard > 256u) {
        return;
    }
    node.hierarchyDepth = depth;
    for (const auto& ch : node.children) {
        if (ch) {
            UpdateSubtreeDepth(*ch, static_cast<uint16_t>(depth + 1u), guard + 1u);
        }
    }
}

bool IsDescendantOrSelfImpl(const scene::SceneNode* ancestor, const scene::SceneNode* node,
                            std::unordered_set<const scene::SceneNode*>& visited, size_t depth) {
    if (!ancestor || !node || depth > 256u || !visited.insert(ancestor).second) {
        return false;
    }
    if (ancestor == node) {
        return true;
    }
    for (const auto& child : ancestor->children) {
        if (IsDescendantOrSelfImpl(child.get(), node, visited, depth + 1u)) {
            return true;
        }
    }
    return false;
}

bool IsDescendantOrSelf(const scene::SceneNode* ancestor, const scene::SceneNode* node) {
    std::unordered_set<const scene::SceneNode*> visited{};
    return IsDescendantOrSelfImpl(ancestor, node, visited, 0u);
}

} // namespace

std::shared_ptr<scene::SceneNode> AddNode(scene::Scene& scene, std::string_view name) {
    auto node = std::make_shared<scene::SceneNode>();
    node->name = std::string{name};
    node->nodeIndex = static_cast<int>(scene.allNodes.size());
    scene.allNodes.push_back(node);
    scene.rootNodes.push_back(node);
    scene.Update();
    return node;
}

void Reparent(scene::Scene& scene, scene::SceneNode& child, scene::SceneNode* newParent) {
    if (newParent && IsDescendantOrSelf(&child, newParent)) {
        return;
    }

    std::shared_ptr<scene::SceneNode> childPtr{};
    std::shared_ptr<scene::SceneNode> parentPtr{};
    for (const auto& n : scene.allNodes) {
        if (n.get() == &child) {
            childPtr = n;
        }
        if (newParent && n.get() == newParent) {
            parentPtr = n;
        }
    }
    if (!childPtr) {
        return;
    }

    DetachFromTree(scene, &child);
    if (newParent) {
        childPtr->parent = parentPtr;
        UpdateSubtreeDepth(*childPtr, static_cast<uint16_t>(newParent->hierarchyDepth + 1u));
        newParent->children.push_back(std::move(childPtr));
    } else {
        childPtr->parent.reset();
        UpdateSubtreeDepth(*childPtr, 0u);
        scene.rootNodes.push_back(std::move(childPtr));
    }
    scene.Update();
}

void AttachLight(scene::Scene& scene, scene::SceneNode& node, const scene::PunctualLight& light) {
    if (node.lightIndex >= 0 && static_cast<size_t>(node.lightIndex) < scene.lights.size()) {
        scene.lights[static_cast<size_t>(node.lightIndex)] = light;
        return;
    }
    scene.lights.push_back(light);
    node.lightIndex = static_cast<int>(scene.lights.size() - 1);
}

std::shared_ptr<scene::SceneNode> InstantiateSubtree(scene::Scene& dst, const scene::SceneNode& prefabRoot,
                                                     scene::SceneNode* parent) {
    std::shared_ptr<scene::SceneNode> parentShared{};
    if (parent) {
        for (const auto& n : dst.allNodes) {
            if (n.get() == parent) {
                parentShared = n;
                break;
            }
        }
    }

    auto cloneRecursive = [&](auto& self, const scene::SceneNode& src, const std::shared_ptr<scene::SceneNode>& dstParent,
                              uint16_t depth, size_t guard) -> std::shared_ptr<scene::SceneNode> {
        if (guard > 256u) {
            return nullptr;
        }
        auto node{std::make_shared<scene::SceneNode>()};
        node->name = src.name;
        node->nodeIndex = static_cast<int>(dst.allNodes.size());
        node->translation = src.translation;
        node->rotation = src.rotation;
        node->scale = src.scale;
        node->localTransform = src.localTransform;
        node->morphWeights = src.morphWeights;
        node->instanceTransforms = src.instanceTransforms;
        node->instanceCustomData = src.instanceCustomData;
        node->mesh = src.mesh; // Zero-copy mesh & material sharing
        node->primitives = src.primitives;
        node->isDynamic = src.isDynamic;
        node->castsShadow = src.castsShadow;
        node->canOcclude = src.canOcclude;
        node->maxRenderDistance = src.maxRenderDistance;
        node->active = src.active;
        node->visible = src.visible;
        node->layerMask = src.layerMask;
        node->tagMask = src.tagMask;
        node->inheritFlags = src.inheritFlags;
        node->parent = dstParent;
        node->hierarchyDepth = depth;
        dst.allNodes.push_back(node);

        for (const auto& ch : src.children) {
            if (ch) {
                if (auto clonedChild{self(self, *ch, node, static_cast<uint16_t>(depth + 1u), guard + 1u)}) {
                    node->children.push_back(std::move(clonedChild));
                }
            }
        }
        return node;
    };

    const uint16_t baseDepth{parent ? static_cast<uint16_t>(parent->hierarchyDepth + 1u) : uint16_t{0}};
    auto clonedRoot{cloneRecursive(cloneRecursive, prefabRoot, parentShared, baseDepth, 0u)};
    if (!clonedRoot) {
        return nullptr;
    }
    if (parentShared) {
        parentShared->children.push_back(clonedRoot);
    } else {
        dst.rootNodes.push_back(clonedRoot);
    }
    dst.Update();
    return clonedRoot;
}

void UnloadSubtree(scene::Scene& scene, scene::SceneNode& root) {
    std::vector<scene::SceneNode*> toRemove;
    std::vector<scene::SceneNode*> stack{&root};
    std::unordered_set<scene::SceneNode*> seen;
    while (!stack.empty()) {
        scene::SceneNode* cur{stack.back()};
        stack.pop_back();
        if (!cur || !seen.insert(cur).second) {
            continue;
        }
        toRemove.push_back(cur);
        for (const auto& ch : cur->children) {
            if (ch) {
                stack.push_back(ch.get());
            }
        }
    }

    DetachFromTree(scene, &root);
    for (scene::SceneNode* dead : toRemove) {
        scene.audioEmitters.Remove(dead->nodeIndex);
        scene.colliders.Remove(dead->nodeIndex);
        dead->children.clear();
        dead->parent.reset();
    }
    std::erase_if(scene.dirtyNodesScratch_, [&](const scene::SceneNode* n) { return seen.contains(const_cast<scene::SceneNode*>(n)); });
    std::erase_if(scene.allNodes, [&](const std::shared_ptr<scene::SceneNode>& n) { return n && seen.contains(n.get()); });
    scene.Update();
}

} // namespace bgl::engine
