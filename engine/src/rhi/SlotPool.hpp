/**
 * @file SlotPool.hpp
 * @brief Contiguous O(1) generational slot pool backing RHI handles inside backend implementations.
 */
#ifndef BGL_RHI_SLOTPOOL_HPP
#define BGL_RHI_SLOTPOOL_HPP

#include "core/SlotPool.hpp"
#include "rhi/Handles.hpp"

namespace bgl::rhi {

template <typename T, typename Tag>
using SlotPool = core::SlotPool<T, Tag>;

} // namespace bgl::rhi

#endif // BGL_RHI_SLOTPOOL_HPP
