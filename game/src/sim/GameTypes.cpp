/**
 * @file GameTypes.cpp
 * @brief Implementation of item metadata lookups and input helpers for medieval::sim.
 */
#include "sim/GameTypes.hpp"
#include <array>

namespace medieval::sim {

namespace {

struct ItemMeta {
    ItemKind kind;
    std::string_view id;
    std::string_view display;
    std::string_view carryProp;
};

constexpr std::array<ItemMeta, kItemCount> kItemTable{{
    {ItemKind::Logs, "logs", "Holz", "log_bundle"},
    {ItemKind::Planks, "planks", "Bretter", "log_bundle"},
    {ItemKind::RawStone, "raw_stone", "Rohstein", "wheelbarrow"},
    {ItemKind::CutStone, "cut_stone", "Quader", "wheelbarrow"},
    {ItemKind::IronOre, "iron_ore", "Eisenerz", "wheelbarrow"},
    {ItemKind::Coal, "coal", "Kohle", "wheelbarrow"},
    {ItemKind::Tools, "tools", "Werkzeug", "crate_goods"},
    {ItemKind::Wheat, "wheat", "Weizen", "wheelbarrow"},
    {ItemKind::Flour, "flour", "Mehl", "flour_sack"},
    {ItemKind::Bread, "bread", "Brot", "bread_basket"},
    {ItemKind::Apples, "apples", "Äpfel", "crate_goods"},
    {ItemKind::Vegetables, "vegetables", "Gemüse", "crate_goods"},
    {ItemKind::Cheese, "cheese", "Käse", "crate_goods"},
    {ItemKind::Fish, "fish", "Fisch", "crate_goods"},
}};

} // namespace

std::optional<ItemKind> ItemKindFromString(std::string_view id) noexcept {
    for (const auto& entry : kItemTable) {
        if (entry.id == id) {
            return entry.kind;
        }
    }
    return std::nullopt;
}

std::string_view ItemKindToString(ItemKind kind) noexcept {
    const size_t idx{static_cast<size_t>(kind)};
    return (idx < kItemCount) ? kItemTable[idx].id : "logs";
}

std::string_view ItemDisplayName(ItemKind kind) noexcept {
    const size_t idx{static_cast<size_t>(kind)};
    return (idx < kItemCount) ? kItemTable[idx].display : "Holz";
}

std::string_view CarryPropForItem(ItemKind kind) noexcept {
    const size_t idx{static_cast<size_t>(kind)};
    return (idx < kItemCount) ? kItemTable[idx].carryProp : "crate_goods";
}

bool IsShortClick(float dragDistancePx, float thresholdPx) noexcept {
    return dragDistancePx < thresholdPx;
}

} // namespace medieval::sim
