/**
 * @file UiThemeSheet.hpp
 * @brief Lightweight CSS/JSON theme stylesheet and named `WidgetStyle` class registry.
 */
#ifndef BGL_UI_UITHEMESHEET_HPP
#define BGL_UI_UITHEMESHEET_HPP

#include "core/Types.hpp"
#include "ui/UiTypes.hpp"
#include <string>
#include <string_view>
#include <unordered_map>

namespace bgl::ui {

/**
 * @enum UiThemePreset
 * @brief Built-in cohesive color palettes shared across engine tools and games.
 */
enum class UiThemePreset : uint8_t {
    DarkStudio = 0,
    ParchmentOak = 1,
    NeonArcade = 2,
};

/**
 * @brief Applies a built-in `UiThemePreset` onto `style`.
 */
void ApplyThemePresetTo(UiThemePreset preset, UiStyle& style) noexcept;

/**
 * @class UiThemeSheet
 * @brief Stores theme overrides and named style classes parsed from a lightweight JSON stylesheet.
 */
class UiThemeSheet {
public:
    /** @brief Parses a JSON theme sheet (`{"theme": {...}, "classes": {"btn": {...}}}`). */
    core::Result<void> LoadFromString(std::string_view jsonText);

    /** @brief Registers or replaces a named `WidgetStyle` patch. */
    void SetClassStyle(std::string_view className, const WidgetStyle& patch);

    /** @brief Returns the registered style patch for `className`, or nullptr if absent. */
    [[nodiscard]] const WidgetStyle* FindClassStyle(std::string_view className) const noexcept;

    /** @brief Applies parsed theme-level colors and metrics onto `style`. */
    void ApplyBaseTo(UiStyle& style) const noexcept;

    /** @brief Removes all theme overrides and registered style classes. */
    void Clear() noexcept;

    [[nodiscard]] size_t ClassCount() const noexcept { return classes_.size(); }

private:
    std::unordered_map<std::string, WidgetStyle> classes_{};
    std::optional<glm::vec4> accent_{};
    std::optional<glm::vec4> windowBg_{};
    std::optional<glm::vec4> panelBg_{};
    std::optional<glm::vec4> widgetBg_{};
    std::optional<glm::vec4> widgetHover_{};
    std::optional<glm::vec4> textPrimary_{};
    std::optional<glm::vec4> textMuted_{};
    std::optional<glm::vec4> windowBorder_{};
    std::optional<float> padding_{};
    std::optional<float> itemSpacing_{};
    std::optional<float> cornerRadius_{};
    std::optional<float> widgetRadius_{};
    std::optional<float> uiScale_{};
};

} // namespace bgl::ui

#endif // BGL_UI_UITHEMESHEET_HPP
