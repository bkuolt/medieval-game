/**
 * @file EventBus.cpp
 * @brief Non-template management methods of bgl::core::EventBus.
 */
#include "core/EventBus.hpp"

namespace bgl::core {

void EventBus::Unsubscribe(SubscriptionId id) noexcept {
    if (id == 0u) {
        return;
    }
    const auto mapIt{idToType_.find(id)};
    if (mapIt == idToType_.end()) {
        return;
    }
    const auto chIt{channels_.find(mapIt->second)};
    if (chIt != channels_.end() && chIt->second) {
        chIt->second->Unsubscribe(id);
    }
    idToType_.erase(mapIt);
}

void EventBus::DispatchQueued() {
    const size_t count{channelOrder_.size()};
    for (size_t i{0}; i < count; ++i) {
        if (i < channelOrder_.size() && channelOrder_[i]) {
            channelOrder_[i]->Dispatch();
        }
    }
}

void EventBus::Clear() noexcept {
    idToType_.clear();
    channelOrder_.clear();
    channels_.clear();
    nextId_ = 1u;
}

} // namespace bgl::core
