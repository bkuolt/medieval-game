/**
 * @file NodeComponents.hpp
 * @brief Modular dense component pools attachable to `bgl::scene::SceneNode` by `nodeIndex`.
 */
#ifndef BGL_SCENE_NODECOMPONENTS_HPP
#define BGL_SCENE_NODECOMPONENTS_HPP

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bgl::scene {

/**
 * @struct AudioEmitterComponent
 * @brief Spatial 3D audio source attached to a `SceneNode` and synchronized with `SoundEngine`.
 */
struct AudioEmitterComponent {
    std::string soundId{};
    std::string filePath{};
    bool loop{true};
    float volume{1.0f};
    float pitch{1.0f};
    bool autoPlay{true};
    bool started{false};
    float minDistance{3.0f};
    float maxDistance{160.0f};
    float rolloff{1.0f};
    float dopplerFactor{1.0f};
    glm::vec3 prevWorldPos{0.0f};
    bool hasPrevPos{false};
};

/**
 * @struct ColliderComponent
 * @brief Lightweight bounding collider/trigger shape attached to a `SceneNode`.
 */
struct ColliderComponent {
    enum class Shape : uint8_t { Box = 0, Sphere = 1, Capsule = 2 };

    Shape shape{Shape::Box};
    glm::vec3 halfExtents{0.5f};
    float radius{0.5f};
    bool isTrigger{false};
    uint32_t collisionLayer{1u};
};

/**
 * @class NodeComponentPool
 * @brief Contiguous dense storage for typed per-node components with O(1) swap-and-pop removal.
 */
template <typename T>
class NodeComponentPool {
public:
    struct Entry {
        int nodeIndex{-1};
        T component{};
    };

    T& EmplaceOrReplace(int nodeIndex, T component) {
        if (const auto it{indexMap_.find(nodeIndex)}; it != indexMap_.end()) {
            entries_[it->second].component = std::move(component);
            return entries_[it->second].component;
        }
        const size_t denseIdx{entries_.size()};
        entries_.push_back(Entry{.nodeIndex = nodeIndex, .component = std::move(component)});
        indexMap_.emplace(nodeIndex, denseIdx);
        return entries_.back().component;
    }

    template <typename Self>
    [[nodiscard]] auto* Get(this Self&& self, int nodeIndex) noexcept {
        using PtrType = std::conditional_t<std::is_const_v<std::remove_reference_t<Self>>, const T*, T*>;
        const auto it{self.indexMap_.find(nodeIndex)};
        if (it == self.indexMap_.end()) {
            return PtrType{nullptr};
        }
        return &self.entries_[it->second].component;
    }

    void Remove(int nodeIndex) noexcept {
        const auto it{indexMap_.find(nodeIndex)};
        if (it == indexMap_.end()) {
            return;
        }
        const size_t deadIdx{it->second};
        const size_t lastIdx{entries_.size() - 1u};
        if (deadIdx != lastIdx) {
            entries_[deadIdx] = std::move(entries_[lastIdx]);
            indexMap_[entries_[deadIdx].nodeIndex] = deadIdx;
        }
        entries_.pop_back();
        indexMap_.erase(it);
    }

    void Clear() noexcept {
        entries_.clear();
        indexMap_.clear();
    }

    [[nodiscard]] std::vector<Entry>& Entries() noexcept { return entries_; }
    [[nodiscard]] const std::vector<Entry>& Entries() const noexcept { return entries_; }
    [[nodiscard]] size_t Size() const noexcept { return entries_.size(); }

private:
    std::vector<Entry> entries_{};
    std::unordered_map<int, size_t> indexMap_{};
};

} // namespace bgl::scene

#endif // BGL_SCENE_NODECOMPONENTS_HPP
