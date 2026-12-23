/**
 * @file UiThemeSheet.cpp
 * @brief Dependency-free JSON-subset parser for retained UI themes and style classes.
 */
#include "ui/UiThemeSheet.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>

namespace bgl::ui {

namespace {

class JsonCursor {
public:
    explicit JsonCursor(std::string_view src) noexcept : s_{src} {}

    void SkipWs() noexcept {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    [[nodiscard]] bool Consume(char ch) noexcept {
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ch) {
            ++pos_;
            return true;
        }
        return false;
    }

    [[nodiscard]] bool Eof() noexcept {
        SkipWs();
        return pos_ >= s_.size();
    }

    [[nodiscard]] char Peek() noexcept {
        SkipWs();
        return (pos_ < s_.size()) ? s_[pos_] : '\0';
    }

    [[nodiscard]] core::Result<std::string> ParseString() {
        SkipWs();
        if (pos_ >= s_.size() || s_[pos_] != '"') {
            return std::unexpected("Expected string");
        }
        ++pos_;
        std::string out;
        while (pos_ < s_.size()) {
            const char c{s_[pos_++]};
            if (c == '"') {
                return out;
            }
            if (c == '\\' && pos_ < s_.size()) {
                out.push_back(s_[pos_++]);
            } else {
                out.push_back(c);
            }
        }
        return std::unexpected("Unterminated string");
    }

    [[nodiscard]] core::Result<float> ParseFloat() {
        SkipWs();
        const size_t start{pos_};
        if (pos_ < s_.size() && (s_[pos_] == '-' || s_[pos_] == '+')) {
            ++pos_;
        }
        while (pos_ < s_.size() && (std::isdigit(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '.')) {
            ++pos_;
        }
        if (pos_ == start) {
            return std::unexpected("Expected number");
        }
        float val{0.0f};
        const auto res{std::from_chars(s_.data() + start, s_.data() + pos_, val)};
        if (res.ec != std::errc{}) {
            return std::unexpected("Invalid number");
        }
        return val;
    }

    [[nodiscard]] core::Result<bool> ParseBool() {
        SkipWs();
        if (s_.substr(pos_).starts_with("true")) {
            pos_ += 4;
            return true;
        }
        if (s_.substr(pos_).starts_with("false")) {
            pos_ += 5;
            return false;
        }
        return std::unexpected("Expected boolean");
    }

    core::Result<void> SkipValue() {
        const char ch{Peek()};
        if (ch == '"') {
            auto r{ParseString()};
            return r ? core::Result<void>{} : std::unexpected(r.error());
        }
        if (ch == '{') {
            ++pos_;
            if (Consume('}')) {
                return {};
            }
            while (true) {
                auto k{ParseString()};
                if (!k) {
                    return std::unexpected(k.error());
                }
                if (!Consume(':')) {
                    return std::unexpected("Expected ':'");
                }
                if (auto v{SkipValue()}; !v) {
                    return v;
                }
                if (Consume('}')) {
                    return {};
                }
                if (!Consume(',')) {
                    return std::unexpected("Expected ',' or '}'");
                }
            }
        }
        if (ch == '[') {
            ++pos_;
            if (Consume(']')) {
                return {};
            }
            while (true) {
                if (auto v{SkipValue()}; !v) {
                    return v;
                }
                if (Consume(']')) {
                    return {};
                }
                if (!Consume(',')) {
                    return std::unexpected("Expected ',' or ']'");
                }
            }
        }
        if (ch == 't' || ch == 'f') {
            auto b{ParseBool()};
            return b ? core::Result<void>{} : std::unexpected(b.error());
        }
        auto f{ParseFloat()};
        return f ? core::Result<void>{} : std::unexpected(f.error());
    }

    [[nodiscard]] core::Result<glm::vec4> ParseColor() {
        const char ch{Peek()};
        if (ch == '"') {
            auto sRes{ParseString()};
            if (!sRes) {
                return std::unexpected(sRes.error());
            }
            std::string_view hex{*sRes};
            if (!hex.empty() && hex.front() == '#') {
                hex.remove_prefix(1);
            }
            if (hex.size() != 6u && hex.size() != 8u) {
                return std::unexpected("Hex color must be #RRGGBB or #RRGGBBAA");
            }
            auto byteAt = [&](size_t idx) -> core::Result<float> {
                unsigned int v{0};
                const auto r{std::from_chars(hex.data() + idx, hex.data() + idx + 2, v, 16)};
                if (r.ec != std::errc{}) {
                    return std::unexpected("Invalid hex byte");
                }
                return static_cast<float>(v) / 255.0f;
            };
            auto r{byteAt(0)};
            auto g{byteAt(2)};
            auto b{byteAt(4)};
            if (!r || !g || !b) {
                return std::unexpected("Invalid hex color");
            }
            float a{1.0f};
            if (hex.size() == 8u) {
                auto ar{byteAt(6)};
                if (!ar) {
                    return std::unexpected("Invalid alpha hex byte");
                }
                a = *ar;
            }
            return glm::vec4{*r, *g, *b, a};
        }
        if (ch == '[') {
            ++pos_;
            glm::vec4 c{0.0f, 0.0f, 0.0f, 1.0f};
            for (int i{0}; i < 4; ++i) {
                auto f{ParseFloat()};
                if (!f) {
                    return std::unexpected(f.error());
                }
                c[i] = *f;
                if (Consume(']')) {
                    return c;
                }
                if (!Consume(',')) {
                    return std::unexpected("Expected ',' or ']'");
                }
            }
            return std::unexpected("Expected ']' after 4 color components");
        }
        return std::unexpected("Expected color string or array");
    }

private:
    std::string_view s_{};
    size_t pos_{0};
};

core::Result<WidgetStyle> ParseWidgetStyleObject(JsonCursor& cur) {
    if (!cur.Consume('{')) {
        return std::unexpected("Expected '{' for style object");
    }
    WidgetStyle out{};
    if (cur.Consume('}')) {
        return out;
    }
    while (true) {
        auto keyRes{cur.ParseString()};
        if (!keyRes) {
            return std::unexpected(keyRes.error());
        }
        if (!cur.Consume(':')) {
            return std::unexpected("Expected ':'");
        }
        const std::string& k{*keyRes};
        if (k == "backgroundColor") {
            auto c{cur.ParseColor()};
            if (!c) {
                return std::unexpected(c.error());
            }
            out.backgroundColor = *c;
        } else if (k == "hoverColor") {
            auto c{cur.ParseColor()};
            if (!c) {
                return std::unexpected(c.error());
            }
            out.hoverColor = *c;
        } else if (k == "activeColor") {
            auto c{cur.ParseColor()};
            if (!c) {
                return std::unexpected(c.error());
            }
            out.activeColor = *c;
        } else if (k == "borderColor") {
            auto c{cur.ParseColor()};
            if (!c) {
                return std::unexpected(c.error());
            }
            out.borderColor = *c;
        } else if (k == "textColor") {
            auto c{cur.ParseColor()};
            if (!c) {
                return std::unexpected(c.error());
            }
            out.textColor = *c;
        } else if (k == "accentColor") {
            auto c{cur.ParseColor()};
            if (!c) {
                return std::unexpected(c.error());
            }
            out.accentColor = *c;
        } else if (k == "cornerRadius") {
            auto f{cur.ParseFloat()};
            if (!f) {
                return std::unexpected(f.error());
            }
            out.cornerRadius = *f;
        } else if (k == "borderWidth") {
            auto f{cur.ParseFloat()};
            if (!f) {
                return std::unexpected(f.error());
            }
            out.borderWidth = *f;
        } else if (k == "padding") {
            auto f{cur.ParseFloat()};
            if (!f) {
                return std::unexpected(f.error());
            }
            out.padding = *f;
        } else if (k == "minWidth") {
            auto f{cur.ParseFloat()};
            if (!f) {
                return std::unexpected(f.error());
            }
            out.minWidth = *f;
        } else if (k == "minHeight") {
            auto f{cur.ParseFloat()};
            if (!f) {
                return std::unexpected(f.error());
            }
            out.minHeight = *f;
        } else if (k == "skewX") {
            auto f{cur.ParseFloat()};
            if (!f) {
                return std::unexpected(f.error());
            }
            out.skewX = *f;
        } else if (k == "frosted") {
            auto b{cur.ParseBool()};
            if (!b) {
                return std::unexpected(b.error());
            }
            out.frosted = *b;
        } else {
            if (auto sk{cur.SkipValue()}; !sk) {
                return std::unexpected(sk.error());
            }
        }
        if (cur.Consume('}')) {
            return out;
        }
        if (!cur.Consume(',')) {
            return std::unexpected("Expected ',' or '}'");
        }
    }
}

} // namespace

core::Result<void> UiThemeSheet::LoadFromString(std::string_view jsonText) {
    JsonCursor cur{jsonText};
    if (!cur.Consume('{')) {
        return std::unexpected("ThemeSheet root must be a JSON object");
    }
    if (cur.Consume('}')) {
        return {};
    }
    while (true) {
        auto keyRes{cur.ParseString()};
        if (!keyRes) {
            return std::unexpected(keyRes.error());
        }
        if (!cur.Consume(':')) {
            return std::unexpected("Expected ':'");
        }
        if (*keyRes == "theme") {
            if (!cur.Consume('{')) {
                return std::unexpected("Expected '{' for 'theme'");
            }
            if (!cur.Consume('}')) {
                while (true) {
                    auto tk{cur.ParseString()};
                    if (!tk) {
                        return std::unexpected(tk.error());
                    }
                    if (!cur.Consume(':')) {
                        return std::unexpected("Expected ':'");
                    }
                    const std::string& tks{*tk};
                    if (tks == "accent") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        accent_ = *c;
                    } else if (tks == "windowBg") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        windowBg_ = *c;
                    } else if (tks == "panelBg") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        panelBg_ = *c;
                    } else if (tks == "widgetBg") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        widgetBg_ = *c;
                    } else if (tks == "widgetHover") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        widgetHover_ = *c;
                    } else if (tks == "textPrimary") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        textPrimary_ = *c;
                    } else if (tks == "textMuted") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        textMuted_ = *c;
                    } else if (tks == "windowBorder") {
                        auto c{cur.ParseColor()};
                        if (!c) {
                            return std::unexpected(c.error());
                        }
                        windowBorder_ = *c;
                    } else if (tks == "padding") {
                        auto f{cur.ParseFloat()};
                        if (!f) {
                            return std::unexpected(f.error());
                        }
                        padding_ = *f;
                    } else if (tks == "itemSpacing") {
                        auto f{cur.ParseFloat()};
                        if (!f) {
                            return std::unexpected(f.error());
                        }
                        itemSpacing_ = *f;
                    } else if (tks == "cornerRadius") {
                        auto f{cur.ParseFloat()};
                        if (!f) {
                            return std::unexpected(f.error());
                        }
                        cornerRadius_ = *f;
                    } else if (tks == "widgetRadius") {
                        auto f{cur.ParseFloat()};
                        if (!f) {
                            return std::unexpected(f.error());
                        }
                        widgetRadius_ = *f;
                    } else if (tks == "uiScale") {
                        auto f{cur.ParseFloat()};
                        if (!f) {
                            return std::unexpected(f.error());
                        }
                        uiScale_ = std::clamp(*f, 0.5f, 2.5f);
                    } else if (auto sk{cur.SkipValue()}; !sk) {
                        return std::unexpected(sk.error());
                    }
                    if (cur.Consume('}')) {
                        break;
                    }
                    if (!cur.Consume(',')) {
                        return std::unexpected("Expected ',' or '}' in theme");
                    }
                }
            }
        } else if (*keyRes == "classes") {
            if (!cur.Consume('{')) {
                return std::unexpected("Expected '{' for 'classes'");
            }
            if (!cur.Consume('}')) {
                while (true) {
                    auto cn{cur.ParseString()};
                    if (!cn) {
                        return std::unexpected(cn.error());
                    }
                    if (!cur.Consume(':')) {
                        return std::unexpected("Expected ':'");
                    }
                    auto ws{ParseWidgetStyleObject(cur)};
                    if (!ws) {
                        return std::unexpected(ws.error());
                    }
                    classes_[*cn] = *ws;
                    if (cur.Consume('}')) {
                        break;
                    }
                    if (!cur.Consume(',')) {
                        return std::unexpected("Expected ',' or '}' in classes");
                    }
                }
            }
        } else {
            if (auto sk{cur.SkipValue()}; !sk) {
                return std::unexpected(sk.error());
            }
        }
        if (cur.Consume('}')) {
            return {};
        }
        if (!cur.Consume(',')) {
            return std::unexpected("Expected ',' or '}' at root");
        }
    }
}

void UiThemeSheet::SetClassStyle(std::string_view className, const WidgetStyle& patch) {
    classes_[std::string{className}] = patch;
}

const WidgetStyle* UiThemeSheet::FindClassStyle(std::string_view className) const noexcept {
    if (className.empty()) {
        return nullptr;
    }
    if (const auto it{classes_.find(std::string{className})}; it != classes_.end()) {
        return &it->second;
    }
    return nullptr;
}

void UiThemeSheet::ApplyBaseTo(UiStyle& style) const noexcept {
    if (accent_) {
        style.accent = *accent_;
    }
    if (windowBg_) {
        style.windowBg = *windowBg_;
    }
    if (panelBg_) {
        style.panelBg = *panelBg_;
    }
    if (widgetBg_) {
        style.widgetBg = *widgetBg_;
    }
    if (widgetHover_) {
        style.widgetHover = *widgetHover_;
    }
    if (textPrimary_) {
        style.textPrimary = *textPrimary_;
    }
    if (textMuted_) {
        style.textMuted = *textMuted_;
    }
    if (windowBorder_) {
        style.windowBorder = *windowBorder_;
    }
    if (padding_) {
        style.padding = *padding_;
    }
    if (itemSpacing_) {
        style.itemSpacing = *itemSpacing_;
    }
    if (cornerRadius_) {
        style.cornerRadius = *cornerRadius_;
    }
    if (widgetRadius_) {
        style.widgetRadius = *widgetRadius_;
    }
    if (uiScale_) {
        style.uiScale = *uiScale_;
    }
}

void UiThemeSheet::Clear() noexcept {
    classes_.clear();
    accent_.reset();
    windowBg_.reset();
    panelBg_.reset();
    widgetBg_.reset();
    widgetHover_.reset();
    textPrimary_.reset();
    textMuted_.reset();
    windowBorder_.reset();
    padding_.reset();
    itemSpacing_.reset();
    cornerRadius_.reset();
    widgetRadius_.reset();
    uiScale_.reset();
}

void ApplyThemePresetTo(UiThemePreset preset, UiStyle& style) noexcept {
    const float preservedScale{style.uiScale};
    const UiEdges preservedSafe{style.safeAreaInsets};
    const bool preservedHover{style.enableHoverEffects};
    style = UiStyle{};
    style.uiScale = preservedScale;
    style.safeAreaInsets = preservedSafe;
    style.enableHoverEffects = preservedHover;

    switch (preset) {
    case UiThemePreset::DarkStudio:
        break;
    case UiThemePreset::ParchmentOak:
        style.windowBg = {0.145f, 0.112f, 0.082f, 0.92f};
        style.panelBg = {0.165f, 0.128f, 0.094f, 0.90f};
        style.groupBg = {0.19f, 0.148f, 0.106f, 0.86f};
        style.headerBg = {0.22f, 0.168f, 0.118f, 0.96f};
        style.windowBorder = {0.46f, 0.34f, 0.20f, 0.95f};
        style.widgetBg = {0.24f, 0.185f, 0.132f, 0.94f};
        style.widgetHover = {0.34f, 0.26f, 0.18f, 0.98f};
        style.widgetActive = {0.60f, 0.44f, 0.18f, 1.0f};
        style.textPrimary = {0.96f, 0.92f, 0.83f, 1.0f};
        style.textMuted = {0.78f, 0.71f, 0.58f, 1.0f};
        style.popupBg = {0.155f, 0.120f, 0.088f, 0.97f};
        style.sliderTrack = {0.12f, 0.092f, 0.068f, 1.0f};
        style.accent = {0.84f, 0.63f, 0.23f, 1.0f};
        style.hoverHighlight = {0.84f, 0.63f, 0.23f, 0.14f};
        style.hoverBorder = {0.84f, 0.63f, 0.23f, 0.75f};
        style.sparklineFill = {0.84f, 0.63f, 0.23f, 0.24f};
        break;
    case UiThemePreset::NeonArcade:
        style.windowBg = {0.06f, 0.09f, 0.14f, 0.86f};
        style.panelBg = {0.06f, 0.09f, 0.14f, 0.78f};
        style.groupBg = {0.045f, 0.068f, 0.11f, 0.72f};
        style.headerBg = {0.08f, 0.13f, 0.20f, 0.96f};
        style.windowBorder = {0.14f, 0.55f, 0.70f, 0.82f};
        style.widgetBg = {0.09f, 0.14f, 0.21f, 0.95f};
        style.widgetHover = {0.13f, 0.22f, 0.32f, 1.0f};
        style.widgetActive = {0.08f, 0.56f, 0.70f, 1.0f};
        style.accent = {0.10f, 0.88f, 0.98f, 1.0f};
        style.hoverHighlight = {0.10f, 0.88f, 0.98f, 0.14f};
        style.hoverBorder = {0.10f, 0.88f, 0.98f, 0.75f};
        style.sparklineFill = {0.10f, 0.88f, 0.98f, 0.24f};
        break;
    }
}

} // namespace bgl::ui
