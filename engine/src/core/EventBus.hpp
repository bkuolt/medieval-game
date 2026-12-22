/**
 * @file EventBus.hpp
 * @brief Typed synchronous and double-buffered queued event bus for decoupled engine modules.
 */
#ifndef BGL_CORE_EVENTBUS_HPP
#define BGL_CORE_EVENTBUS_HPP

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bgl::core {

/**
 * @class EventBus
 * @brief Dispatches typed value events immediately or via a double-buffered per-frame queue.
 */
class EventBus {
public:
    using SubscriptionId = uint64_t;

    EventBus() = default;
    ~EventBus() = default;
    EventBus(const EventBus&) = delete;
    EventBus& operator=(const EventBus&) = delete;
    EventBus(EventBus&&) noexcept = default;
    EventBus& operator=(EventBus&&) noexcept = default;

    /**
     * @brief Registers a listener for `TEvent`; returns an opaque subscription ID.
     */
    template <typename TEvent>
    SubscriptionId Subscribe(std::function<void(const TEvent&)> handler) {
        if (!handler) {
            return 0u;
        }
        auto& ch{GetOrCreateChannel<TEvent>()};
        const SubscriptionId id{nextId_++};
        ch.listeners.push_back(typename Channel<TEvent>::Listener{.id = id, .fn = std::move(handler)});
        idToType_.emplace(id, std::type_index{typeid(TEvent)});
        return id;
    }

    /**
     * @brief Removes a previously registered listener by ID (safe no-op for unknown IDs).
     */
    void Unsubscribe(SubscriptionId id) noexcept;

    /**
     * @brief Immediately invokes all current listeners for `TEvent`.
     */
    template <typename TEvent>
    void Emit(const TEvent& event) const {
        const auto it{channels_.find(std::type_index{typeid(TEvent)})};
        if (it == channels_.end() || !it->second) {
            return;
        }
        const auto& ch{*static_cast<const Channel<TEvent>*>(it->second.get())};
        const size_t count{ch.listeners.size()};
        for (size_t i{0}; i < count; ++i) {
            if (i < ch.listeners.size() && ch.listeners[i].fn) {
                ch.listeners[i].fn(event);
            }
        }
    }

    /**
     * @brief Queues an event into the write buffer for delivery during `DispatchQueued()`.
     */
    template <typename TEvent>
    void Enqueue(TEvent event) {
        auto& ch{GetOrCreateChannel<TEvent>()};
        ch.pendingWrite.push_back(std::move(event));
    }

    /**
     * @brief Flushes all queued events across all channels using double-buffering.
     */
    void DispatchQueued();

    /**
     * @brief Discards all queued events and registered listeners.
     */
    void Clear() noexcept;

    [[nodiscard]] size_t ListenerCount() const noexcept { return idToType_.size(); }

private:
    struct IChannel {
        virtual ~IChannel() = default;
        virtual void Unsubscribe(SubscriptionId id) noexcept = 0;
        virtual void Dispatch() = 0;
        virtual void ClearQueue() noexcept = 0;
    };

    template <typename TEvent>
    struct Channel final : IChannel {
        struct Listener {
            SubscriptionId id{0};
            std::function<void(const TEvent&)> fn{};
        };
        std::vector<Listener> listeners{};
        std::vector<TEvent> pendingWrite{};
        std::vector<TEvent> pendingRead{};

        void Unsubscribe(SubscriptionId id) noexcept override {
            std::erase_if(listeners, [id](const Listener& l) { return l.id == id; });
        }

        void Dispatch() override {
            if (pendingWrite.empty()) {
                return;
            }
            pendingRead.clear();
            std::swap(pendingRead, pendingWrite);
            for (const auto& ev : pendingRead) {
                const size_t count{listeners.size()};
                for (size_t i{0}; i < count; ++i) {
                    if (i < listeners.size() && listeners[i].fn) {
                        listeners[i].fn(ev);
                    }
                }
            }
            pendingRead.clear();
        }

        void ClearQueue() noexcept override {
            pendingWrite.clear();
            pendingRead.clear();
        }
    };

    template <typename TEvent>
    Channel<TEvent>& GetOrCreateChannel() {
        const std::type_index key{typeid(TEvent)};
        auto it{channels_.find(key)};
        if (it == channels_.end()) {
            auto ch{std::make_unique<Channel<TEvent>>()};
            Channel<TEvent>* ptr{ch.get()};
            channels_.emplace(key, std::move(ch));
            channelOrder_.push_back(ptr);
            return *ptr;
        }
        return *static_cast<Channel<TEvent>*>(it->second.get());
    }

    SubscriptionId nextId_{1u};
    std::unordered_map<std::type_index, std::unique_ptr<IChannel>> channels_{};
    std::vector<IChannel*> channelOrder_{};
    std::unordered_map<SubscriptionId, std::type_index> idToType_{};
};

/**
 * @class ScopedSubscription
 * @brief RAII guard that automatically unsubscribes on destruction.
 */
class ScopedSubscription {
public:
    ScopedSubscription() = default;
    ScopedSubscription(EventBus& bus, EventBus::SubscriptionId id) noexcept : bus_{&bus}, id_{id} {}
    ~ScopedSubscription() { Reset(); }

    ScopedSubscription(const ScopedSubscription&) = delete;
    ScopedSubscription& operator=(const ScopedSubscription&) = delete;

    ScopedSubscription(ScopedSubscription&& other) noexcept
        : bus_{std::exchange(other.bus_, nullptr)}, id_{std::exchange(other.id_, 0u)} {}
    ScopedSubscription& operator=(ScopedSubscription&& other) noexcept {
        if (this != &other) {
            Reset();
            bus_ = std::exchange(other.bus_, nullptr);
            id_ = std::exchange(other.id_, 0u);
        }
        return *this;
    }

    void Reset() noexcept {
        if (bus_ && id_ != 0u) {
            bus_->Unsubscribe(id_);
        }
        bus_ = nullptr;
        id_ = 0u;
    }

private:
    EventBus* bus_{nullptr};
    EventBus::SubscriptionId id_{0u};
};

} // namespace bgl::core

#endif // BGL_CORE_EVENTBUS_HPP
