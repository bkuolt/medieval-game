/**
 * @file UiTreeHelpers.hpp
 * @brief Internal template and option-storage helpers shared across UiTree and UiWidget TUs.
 */
#ifndef BGL_UI_TREE_HELPERS_HPP
#define BGL_UI_TREE_HELPERS_HPP

#include "ui/UiContext.hpp"
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bgl::ui::tree_detail {

/** @brief Helper for building `std::visit` overload sets from lambdas. */
template <class... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};

/** @brief Copies option labels into owning string storage and resets parallel shaped-text caches. */
inline void CopyOptionsToStorage(std::vector<std::string>& dst, std::vector<CachedText>& caches,
                                 std::span<const std::string_view> src) {
    dst.clear();
    dst.reserve(src.size());
    for (std::string_view opt : src) {
        dst.emplace_back(opt);
    }
    caches.assign(dst.size(), CachedText{});
}

/** @brief Appends two triangle indices (`0,1,2, 0,2,3`) for a quad starting at `baseVertex`. */
inline void AppendQuadIndices(std::vector<uint32_t>& idxs, uint32_t baseVertex) {
    idxs.push_back(baseVertex + 0u);
    idxs.push_back(baseVertex + 1u);
    idxs.push_back(baseVertex + 2u);
    idxs.push_back(baseVertex + 0u);
    idxs.push_back(baseVertex + 2u);
    idxs.push_back(baseVertex + 3u);
}

} // namespace bgl::ui::tree_detail

#endif // BGL_UI_TREE_HELPERS_HPP
