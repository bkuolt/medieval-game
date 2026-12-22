/**
 * @file Handle.hpp
 * @brief Generational 64-bit resource handles and C++23 ResourceHandle concept.
 */
#ifndef BGL_CORE_HANDLE_HPP
#define BGL_CORE_HANDLE_HPP

#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>

namespace bgl::core {

/**
 * @struct Handle
 * @brief Lightweight, trivially-copyable 64-bit generational resource identifier.
 * @tparam Tag Phantom tag type distinguishing resource kinds at compile time.
 */
template <typename Tag>
struct Handle {
    using TagType = Tag;

    uint32_t index{0};
    uint32_t generation{0};

    constexpr Handle() noexcept = default;
    constexpr Handle(std::nullptr_t) noexcept {}
    constexpr Handle(uint32_t idx, uint32_t gen) noexcept : index{idx}, generation{gen} {}

    [[nodiscard]] static constexpr Handle FromParts(uint32_t idx, uint32_t gen) noexcept { return Handle{idx, gen}; }

    [[nodiscard]] static constexpr Handle Unpack(uint64_t packed) noexcept {
        return Handle{static_cast<uint32_t>(packed & 0xFFFFFFFFULL), static_cast<uint32_t>(packed >> 32u)};
    }

    constexpr Handle& operator=(std::nullptr_t) noexcept {
        index = 0;
        generation = 0;
        return *this;
    }

    [[nodiscard]] constexpr bool IsValid() const noexcept { return generation != 0u; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return IsValid(); }
    [[nodiscard]] constexpr uint64_t Pack() const noexcept {
        return (static_cast<uint64_t>(generation) << 32u) | static_cast<uint64_t>(index);
    }

    [[nodiscard]] constexpr bool operator==(const Handle&) const noexcept = default;
    [[nodiscard]] constexpr auto operator<=>(const Handle&) const noexcept = default;
    [[nodiscard]] constexpr bool operator==(std::nullptr_t) const noexcept { return !IsValid(); }
};

/**
 * @concept ResourceHandle
 * @brief Constrains types to instantiations of `bgl::core::Handle<Tag>`.
 */
template <typename H>
concept ResourceHandle = requires(const H h) {
    typename H::TagType;
    requires std::same_as<H, Handle<typename H::TagType>>;
    requires std::is_trivially_copyable_v<H>;
    requires(sizeof(H) == sizeof(uint64_t));
    { h.IsValid() } noexcept -> std::same_as<bool>;
    { h.Pack() } noexcept -> std::same_as<uint64_t>;
};

} // namespace bgl::core

template <typename Tag>
struct std::hash<bgl::core::Handle<Tag>> {
    [[nodiscard]] constexpr size_t operator()(bgl::core::Handle<Tag> h) const noexcept {
        return std::hash<uint64_t>{}(h.Pack());
    }
};

#endif // BGL_CORE_HANDLE_HPP
