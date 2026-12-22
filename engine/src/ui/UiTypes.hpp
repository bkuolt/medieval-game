/**
 * @file UiTypes.hpp
 * @brief Core data types, descriptors, generational node IDs, and node storage for the retained-mode UI.
 */
#ifndef BGL_UI_UITYPES_HPP
#define BGL_UI_UITYPES_HPP

#include "rhi/Handles.hpp"
#include "ui/font/UiTextShaper.hpp"
#include <algorithm>
#include <compare>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bgl::ui {

using font::TextAlign;

/**
 * @struct TextStyle
 * @brief Typography, wrapping, alignment, rich-text, and outline options for retained labels.
 */
struct TextStyle {
    TextAlign align{TextAlign::Left};
    bool wordWrap{false};
    uint32_t maxLines{0};
    float lineHeightScale{1.0f};
    float letterSpacing{0.0f};
    bool richText{false};
    bool tabularDigits{false};
    glm::vec4 outlineColor{0.0f};
    float outlineWidth{0.0f};
};

/**
 * @struct UiId
 * @brief Lightweight 64-bit generational identifier for retained UI nodes.
 */
struct UiId {
    uint32_t index{0};
    uint32_t generation{0};

    [[nodiscard]] constexpr bool IsValid() const noexcept { return generation != 0u; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return IsValid(); }
    [[nodiscard]] constexpr uint64_t Pack() const noexcept {
        return (static_cast<uint64_t>(generation) << 32u) | static_cast<uint64_t>(index);
    }
    [[nodiscard]] static constexpr UiId Unpack(uint64_t packed) noexcept {
        return UiId{static_cast<uint32_t>(packed & 0xFFFFFFFFULL), static_cast<uint32_t>(packed >> 32u)};
    }
    [[nodiscard]] constexpr bool operator==(const UiId&) const noexcept = default;
    [[nodiscard]] constexpr auto operator<=>(const UiId&) const noexcept = default;
};

/**
 * @struct UiVertex
 * @brief Vertex layout for batched SDF UI boxes, drop shadows, frosted glass panels, HSV pickers, and text.
 */
struct UiVertex {
    glm::vec2 pos{0.0f};
    glm::vec2 uv{0.0f};
    glm::vec4 color{1.0f};
    glm::vec4 sdfRect{0.0f};  ///< (halfW, halfH, cornerRadius, borderOrBlur) or HSV params
    glm::vec4 auxColor{0.0f}; ///< Border RGBA, glass tint, or gradient endpoint RGBA
    float isSdf{0.0f}; ///< 0=solid/grad, 1=SDF glyph, 2=SDF box, 3=shadow, 4=frosted glass, 5=HSV, 6=icon, 7=circle
    float extra{0.0f}; ///< Optional per-vertex parameter (e.g. horizontal skewX tan(angle) for Mode 0/2)
};

/**
 * @struct UiRect
 * @brief Screen-space axis-aligned rectangle in logical pixels.
 */
struct UiRect {
    float x{0.0f};
    float y{0.0f};
    float w{0.0f};
    float h{0.0f};

    [[nodiscard]] constexpr bool Contains(float px, float py) const noexcept {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }

    [[nodiscard]] static constexpr UiRect Intersect(const UiRect& a, const UiRect& b) noexcept {
        const float x0{std::max(a.x, b.x)};
        const float y0{std::max(a.y, b.y)};
        const float x1{std::min(a.x + a.w, b.x + b.w)};
        const float y1{std::min(a.y + a.h, b.y + b.h)};
        return UiRect{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    }
};

enum class UiCursor : uint8_t {
    Arrow = 0,
    Hand = 1,
    IBeam = 2,
    ResizeNWSE = 3,
};

enum class Align : uint8_t {
    Start = 0,
    Center = 1,
    End = 2,
    Stretch = 3,
};

enum class FocusDirection : uint8_t {
    Up = 0,
    Down = 1,
    Left = 2,
    Right = 3,
};

enum class JustifyContent : uint8_t {
    Start = 0,
    Center = 1,
    End = 2,
    SpaceBetween = 3,
    SpaceAround = 4,
};

enum class UiSizeUnit : uint8_t {
    Auto = 0,
    Px = 1,
    Percent = 2,
    Flex = 3,
};

/**
 * @struct UiSizeSpec
 * @brief Declarative size specification supporting Auto, fixed pixels, percentage, and flex weight.
 */
struct UiSizeSpec {
    UiSizeUnit unit{UiSizeUnit::Auto};
    float value{0.0f};

    [[nodiscard]] static constexpr UiSizeSpec Auto() noexcept { return {}; }
    [[nodiscard]] static constexpr UiSizeSpec Px(float px) noexcept { return {UiSizeUnit::Px, px}; }
    [[nodiscard]] static constexpr UiSizeSpec Percent(float pct) noexcept { return {UiSizeUnit::Percent, pct}; }
    [[nodiscard]] static constexpr UiSizeSpec Flex(float weight = 1.0f) noexcept { return {UiSizeUnit::Flex, weight}; }
};

/**
 * @struct UiEdges
 * @brief Margin, padding, or safe-area insets in logical pixels.
 */
struct UiEdges {
    float left{0.0f};
    float top{0.0f};
    float right{0.0f};
    float bottom{0.0f};

    [[nodiscard]] static constexpr UiEdges Uniform(float v) noexcept { return {v, v, v, v}; }
    [[nodiscard]] static constexpr UiEdges HV(float h, float v) noexcept { return {h, v, h, v}; }
};

/**
 * @struct UiTransform2D
 * @brief Per-node post-layout 2D transform around normalized widget pivot.
 */
struct UiTransform2D {
    glm::vec2 translate{0.0f};
    glm::vec2 scale{1.0f};
    float rotationRad{0.0f};
    glm::vec2 pivot{0.5f, 0.5f};

    [[nodiscard]] bool IsIdentity() const noexcept {
        return translate.x == 0.0f && translate.y == 0.0f && scale.x == 1.0f && scale.y == 1.0f &&
               rotationRad == 0.0f;
    }
};

enum class ToggleStyle : uint8_t {
    PillSwitch = 0,
    CheckBox = 1,
    CardToggle = 2,
    ButtonToggle = 3,
};

using font::UiIcon;

/**
 * @struct WidgetStyle
 * @brief Per-widget sparse style patch; only set `std::optional` fields override theme defaults.
 */
struct WidgetStyle {
    std::optional<glm::vec4> backgroundColor{};
    std::optional<glm::vec4> hoverColor{};
    std::optional<glm::vec4> activeColor{};
    std::optional<glm::vec4> borderColor{};
    std::optional<glm::vec4> textColor{};
    std::optional<glm::vec4> accentColor{};
    std::optional<float> borderWidth{};
    std::optional<float> cornerRadius{};
    std::optional<float> padding{};
    std::optional<float> fontSizeScale{};
    std::optional<float> opacity{};
    std::optional<TextAlign> textAlign{};
    std::optional<bool> frosted{};
    std::optional<bool> hoverEffects{};
    std::optional<float> minWidth{};
    std::optional<float> minHeight{};
    std::optional<float> skewX{};
};

/**
 * @brief Merges set fields of `patch` into `dst`; returns true if any field changed.
 */
[[nodiscard]] inline bool MergeWidgetStyle(WidgetStyle& dst, const WidgetStyle& patch) noexcept {
    bool changed{false};
    auto apply = [&]<typename T>(std::optional<T>& target, const std::optional<T>& src) {
        if (src.has_value() && target != src) {
            target = src;
            changed = true;
        }
    };
    apply(dst.backgroundColor, patch.backgroundColor);
    apply(dst.hoverColor, patch.hoverColor);
    apply(dst.activeColor, patch.activeColor);
    apply(dst.borderColor, patch.borderColor);
    apply(dst.textColor, patch.textColor);
    apply(dst.accentColor, patch.accentColor);
    apply(dst.borderWidth, patch.borderWidth);
    apply(dst.cornerRadius, patch.cornerRadius);
    apply(dst.padding, patch.padding);
    apply(dst.fontSizeScale, patch.fontSizeScale);
    apply(dst.opacity, patch.opacity);
    apply(dst.textAlign, patch.textAlign);
    apply(dst.frosted, patch.frosted);
    apply(dst.hoverEffects, patch.hoverEffects);
    apply(dst.minWidth, patch.minWidth);
    apply(dst.minHeight, patch.minHeight);
    apply(dst.skewX, patch.skewX);
    return changed;
}

/**
 * @struct UiInputState
 * @brief Per-frame pointer and navigation input passed to `UiContext::Update()`.
 */
struct UiInputState {
    float mouseX{0.0f};
    float mouseY{0.0f};
    bool mouseDown{false};
    bool mousePressed{false};
    bool mouseReleased{false};
    bool leftDoubleClick{false};
    bool rightMousePressed{false};
    bool rightMouseReleased{false};
    float wheelDelta{0.0f};
    bool escapePressed{false};
    bool tabPressed{false};
    bool shiftHeld{false};
    bool spacePressed{false};
    bool enterPressed{false};
    bool backspacePressed{false};
    bool deletePressed{false};
    bool leftPressed{false};
    bool rightPressed{false};
    bool navUpPressed{false};
    bool navDownPressed{false};
    bool navLeftPressed{false};
    bool navRightPressed{false};
    bool navConfirmPressed{false};
    bool navCancelPressed{false};
    bool homePressed{false};
    bool endPressed{false};
    bool copyPressed{false};
    bool cutPressed{false};
    bool selectAllPressed{false};
    std::string textInputUtf8{};
    std::string pasteTextUtf8{};
    std::string capturedKeyName{};

    /** @brief Resets all transient per-frame edge flags and text buffers at the start of a frame. */
    void BeginFrame() noexcept {
        mousePressed = false;
        mouseReleased = false;
        leftDoubleClick = false;
        rightMousePressed = false;
        rightMouseReleased = false;
        wheelDelta = 0.0f;
        escapePressed = false;
        tabPressed = false;
        spacePressed = false;
        enterPressed = false;
        backspacePressed = false;
        deletePressed = false;
        leftPressed = false;
        rightPressed = false;
        navUpPressed = false;
        navDownPressed = false;
        navLeftPressed = false;
        navRightPressed = false;
        navConfirmPressed = false;
        navCancelPressed = false;
        homePressed = false;
        endPressed = false;
        copyPressed = false;
        cutPressed = false;
        selectAllPressed = false;
        textInputUtf8.clear();
        pasteTextUtf8.clear();
        capturedKeyName.clear();
    }
};

/**
 * @enum MessageBoxType
 * @brief Semantic severity and accent style for frosted-glass modal message boxes.
 */
enum class MessageBoxType : uint8_t {
    Info = 0,
    Warning = 1,
    Error = 2,
    Confirm = 3,
};

/**
 * @enum Anchor
 * @brief Viewport docking anchor for top-level windows and standalone panels.
 */
enum class Anchor : uint8_t {
    Custom = 0,
    TopLeft = 1,
    TopRight = 2,
    BottomLeft = 3,
    BottomRight = 4,
    Center = 5,
};

/**
 * @struct UiStyle
 * @brief Glassmorphic dark UI theme styling and hover animation parameters.
 */
struct UiStyle {
    glm::vec4 windowBg{0.075f, 0.085f, 0.110f, 0.88f};
    glm::vec4 panelBg{0.095f, 0.110f, 0.145f, 0.90f};
    glm::vec4 groupBg{0.065f, 0.075f, 0.100f, 0.72f};
    glm::vec4 windowBorder{0.28f, 0.34f, 0.44f, 0.85f};
    glm::vec4 headerBg{0.115f, 0.140f, 0.190f, 0.96f};
    glm::vec4 widgetBg{0.145f, 0.165f, 0.215f, 1.0f};
    glm::vec4 widgetHover{0.21f, 0.25f, 0.33f, 1.0f};
    glm::vec4 widgetActive{0.18f, 0.48f, 0.82f, 1.0f};
    glm::vec4 accent{0.24f, 0.62f, 0.96f, 1.0f};
    glm::vec4 textPrimary{0.93f, 0.95f, 0.98f, 1.0f};
    glm::vec4 textMuted{0.64f, 0.69f, 0.76f, 1.0f};
    glm::vec4 popupBg{0.105f, 0.120f, 0.155f, 0.97f};
    glm::vec4 shadowColor{0.0f, 0.0f, 0.0f, 0.50f};
    glm::vec4 sliderTrack{0.11f, 0.13f, 0.17f, 1.0f};
    glm::vec4 sparklineFill{0.24f, 0.62f, 0.96f, 0.24f};
    glm::vec4 hoverHighlight{0.24f, 0.62f, 0.96f, 0.14f};
    glm::vec4 hoverBorder{0.24f, 0.62f, 0.96f, 0.75f};
    glm::vec4 modalBackdrop{0.025f, 0.035f, 0.060f, 0.72f};

    float padding{10.0f};
    float itemSpacing{6.0f};
    float rowHeight{24.0f};
    float headerHeight{28.0f};
    float textScale{0.625f};
    float uiScale{1.0f};
    float cornerRadius{6.0f};
    float widgetRadius{4.0f};
    float shadowBlur{14.0f};

    bool enableHoverEffects{true};
    float hoverTransitionSpeed{14.0f};
    float hoverGlowStrength{1.0f};
    float hoverBorderGlow{0.35f};
    float hoverLiftPx{0.0f};
    float tooltipDelaySec{0.35f};
    UiEdges safeAreaInsets{};
};

/**
 * @enum UiDirtyFlags
 * @brief Bitmask tracking layout, shaped text, and vertex geometry invalidation.
 */
enum class UiDirtyFlags : uint8_t {
    None = 0,
    Layout = 1u << 0u,
    Geometry = 1u << 1u,
    Text = 1u << 2u,
    All = Layout | Geometry | Text,
};

[[nodiscard]] constexpr UiDirtyFlags operator|(UiDirtyFlags a, UiDirtyFlags b) noexcept {
    return static_cast<UiDirtyFlags>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

[[nodiscard]] constexpr UiDirtyFlags operator&(UiDirtyFlags a, UiDirtyFlags b) noexcept {
    return static_cast<UiDirtyFlags>(static_cast<uint8_t>(a) & static_cast<uint8_t>(b));
}

constexpr UiDirtyFlags& operator|=(UiDirtyFlags& a, UiDirtyFlags b) noexcept {
    a = a | b;
    return a;
}

[[nodiscard]] constexpr bool HasDirtyFlag(UiDirtyFlags flags, UiDirtyFlags bit) noexcept {
    return (static_cast<uint8_t>(flags) & static_cast<uint8_t>(bit)) != 0u;
}

[[nodiscard]] constexpr glm::vec4 WithAlpha(const glm::vec4& c, float alpha) noexcept {
    return glm::vec4{c.r, c.g, c.b, alpha};
}

// --- Creation Descriptors ---

struct WindowDesc {
    std::string title{};
    float x{-1.0f}; ///< < 0 auto-docks near top-right viewport corner when anchor == Custom
    float y{16.0f};
    float width{310.0f};
    Anchor anchor{Anchor::Custom};
    bool draggable{true};
    bool visible{true};
};

struct PanelDesc {
    std::string title{};
    float x{0.0f};
    float y{0.0f};
    float width{280.0f};
    float height{0.0f}; ///< 0 = auto-fit children
    Anchor anchor{Anchor::Custom};
    bool collapsible{false};
    bool open{true};
    bool frosted{true};
    bool showShadow{true};
    bool hoverable{true};
    bool resizable{false};
    bool accentBar{false};
    float padding{10.0f};
    float cornerRadius{-1.0f};
    glm::vec4 backgroundColor{0.0f};
    glm::vec4 borderColor{0.0f};
    bool visible{true};
};

struct SectionDesc {
    std::string label{};
    bool open{true};
    bool visible{true};
};

struct ContainerDesc {
    bool horizontal{false};
    uint32_t columns{2};
    float spacing{6.0f};
    float padding{6.0f};
    float width{0.0f};
    float height{0.0f};
    float itemWidth{0.0f};
    Align align{Align::Start};
    bool wrap{false};
    bool flex{false};
    JustifyContent justify{JustifyContent::Start};
    Align alignItems{Align::Stretch};
    bool showBackground{false};
    bool showBorder{false};
    bool hoverable{false};
    glm::vec4 backgroundColor{0.0f};
    glm::vec4 borderColor{0.0f};
    float cornerRadius{-1.0f};
    bool visible{true};
};

struct GroupDesc {
    std::string label{};
    bool border{true};
    bool collapsible{false};
    bool open{true};
    bool visible{true};
};

struct ScrollAreaDesc {
    float maxHeight{200.0f};
    bool visible{true};
};

struct LabelDesc {
    std::string text{};
    glm::vec4 color{0.93f, 0.95f, 0.98f, 1.0f};
    TextStyle style{};
    bool visible{true};
    glm::vec4 iconUvRect{0.0f};
    float iconSize{16.0f};
};

struct ButtonDesc {
    std::string label{};
    glm::vec4 iconUvRect{0.0f};
    float iconSize{16.0f};
    std::function<void()> onClick{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct ImageDesc {
    glm::vec4 uvRect{0.0f, 0.0f, 1.0f, 1.0f};
    glm::vec2 size{24.0f, 24.0f};
    glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
    std::string tooltip{};
    bool visible{true};
};

enum class CanvasCmdKind : uint8_t {
    Line = 0,
    Rect = 1,
    RoundedRect = 2,
    Circle = 3,
};

/**
 * @struct CanvasCommand
 * @brief Retained or dynamic 2D vector draw primitive relative to the Canvas widget's top-left origin.
 */
struct CanvasCommand {
    CanvasCmdKind kind{CanvasCmdKind::Line};
    glm::vec2 p0{0.0f};
    glm::vec2 p1{0.0f};
    float radius{4.0f};
    float thickness{1.5f};
    glm::vec4 color{1.0f};
    glm::vec4 auxColor{0.0f};
    bool filled{true};
};

struct CanvasDesc {
    float width{0.0f};
    float height{120.0f};
    bool showBackground{true};
    glm::vec4 backgroundColor{0.0f};
    glm::vec4 borderColor{0.0f};
    std::function<void(std::vector<CanvasCommand>&, const UiRect&)> onPaint{};
    std::string tooltip{};
    bool visible{true};
};

struct NineSliceDesc {
    glm::vec2 size{120.0f, 48.0f};
    glm::vec4 uvRect{0.0f, 0.0f, 1.0f, 1.0f};
    UiEdges borderPx{8.0f, 8.0f, 8.0f, 8.0f};
    UiEdges uvBorder{0.25f, 0.25f, 0.25f, 0.25f};
    glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
    std::string tooltip{};
    bool visible{true};
};

struct ViewportDesc {
    float width{0.0f};
    float height{180.0f};
    rhi::TextureViewHandle textureView{};
    glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec4 borderColor{0.0f};
    float cornerRadius{4.0f};
    bool flipY{false};
    std::function<void(const UiRect&)> onClick{};
    std::string tooltip{};
    bool visible{true};
};

struct VirtualListDesc {
    size_t itemCount{0};
    float rowHeight{24.0f};
    float maxHeight{200.0f};
    size_t selectedIndex{std::numeric_limits<size_t>::max()};
    std::function<std::string(size_t index)> getLabel{};
    std::function<void(size_t index)> onSelect{};
    std::string tooltip{};
    bool visible{true};
};

struct KeybindDesc {
    std::string label{};
    std::string bindingText{"None"};
    std::string* bind{nullptr};
    std::function<void(std::string_view)> onChange{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct SplitViewDesc {
    bool horizontal{true};
    float ratio{0.5f};
    float minPaneSize{48.0f};
    float splitterThickness{6.0f};
    float width{0.0f};
    float height{240.0f};
    bool visible{true};
};

struct CheckboxDesc {
    std::string label{};
    bool value{false};
    bool* bind{nullptr};
    std::function<void(bool)> onChange{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct ToggleDesc {
    std::string label{};
    std::string description{};
    bool value{false};
    bool* bind{nullptr};
    std::function<void(bool)> onChange{};
    std::string tooltip{};
    ToggleStyle style{ToggleStyle::PillSwitch};
    UiIcon icon{UiIcon::None};
    glm::vec4 onColor{0.0f};
    glm::vec4 offColor{0.0f};
    bool enabled{true};
    bool visible{true};
};

struct OptionDesc {
    std::string label{};
    bool selected{false};
    std::function<void()> onSelect{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct OptionGroupDesc {
    std::string label{};
    std::vector<std::string> options{};
    size_t selectedIndex{0};
    size_t* bind{nullptr};
    bool horizontal{false};
    bool allowDeselect{false};
    bool multiSelect{false};
    std::function<void(size_t)> onChange{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct SliderDesc {
    std::string label{};
    float min{0.0f};
    float max{1.0f};
    float step{0.0f};
    float value{0.0f};
    std::optional<float> defaultValue{};
    float* bind{nullptr};
    std::string format{"{:.2f}"};
    std::function<void(float)> onChange{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct DropdownDesc {
    std::string label{};
    std::vector<std::string> options{};
    size_t selectedIndex{0};
    size_t* bind{nullptr};
    std::function<void(size_t)> onChange{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct ColorPickerDesc {
    std::string label{};
    glm::vec3 color{1.0f};
    glm::vec3* bind{nullptr};
    std::function<void(const glm::vec3&)> onChange{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

enum class ProgressTextMode : uint8_t {
    None = 0,
    Percent = 1,
    Ratio = 2,
    Custom = 3,
};

enum class LoadingMode : uint8_t {
    FullscreenModal = 0,
    FloatingBanner = 1,
};

struct ProgressDesc {
    float fraction{0.0f};
    std::string statusText{};
    std::string label{};
    ProgressTextMode textMode{ProgressTextMode::Percent};
    float height{18.0f};
    bool showStripes{false};
    bool smoothAnimation{true};
    glm::vec4 fillColor{0.0f};
    WidgetStyle style{};
    bool visible{true};
};

struct MessageBoxDesc {
    std::string id{};
    std::string title{};
    std::string message{};
    std::string details{};
    MessageBoxType type{MessageBoxType::Info};
    std::vector<std::string> buttons{};
    int defaultButtonIndex{0};
    int cancelButtonIndex{-1};
    std::string dontAskAgainLabel{};
    bool* dontAskAgainBind{nullptr};
    std::function<void(int)> onResult{};
    bool dimBackground{true};
    float maxWidth{480.0f};
};

struct DialogDesc {
    std::string title{};
    bool modal{true};
    bool closeable{true};
    bool draggable{true};
    float width{420.0f};
    float maxHeight{0.0f};
    std::function<void()> onClose{};
    WidgetStyle style{};
};

struct ToastDesc {
    std::string message{};
    MessageBoxType type{MessageBoxType::Info};
    float durationSec{3.0f};
    bool dismissible{true};
};

struct LoadingScreenDesc {
    LoadingMode mode{LoadingMode::FullscreenModal};
    std::string title{};
    std::string stageText{};
    std::string detailText{};
    float fraction{-1.0f};
    bool showEta{false};
    bool cancelable{false};
    std::function<void()> onCancel{};
    bool autoFadeOnComplete{false};
};

struct TabsDesc {
    size_t activeTab{0};
    size_t* bind{nullptr};
    std::function<void(size_t)> onChange{};
    bool visible{true};
};

struct TextInputDesc {
    std::string label{};
    std::string placeholder{};
    std::string value{};
    std::string* bind{nullptr};
    std::function<void(std::string_view)> onChange{};
    std::function<void(std::string_view)> onSubmit{};
    bool searchBox{false};
    size_t maxLength{256};
    bool enabled{true};
    bool visible{true};
};

struct SparklineDesc {
    std::string label{};
    std::vector<float> values{};
    float minValue{0.0f};
    float maxValue{0.0f};
    float height{40.0f};
    glm::vec4 lineColor{0.24f, 0.78f, 0.96f, 1.0f};
    bool visible{true};
};

struct BadgeDesc {
    float x{0.0f};
    float y{0.0f};
    std::string text{};
    glm::vec4 accentColor{0.24f, 0.62f, 0.96f, 1.0f};
    bool visible{true};
};

struct LoadingBannerDesc {
    std::string title{};
    float fraction{-1.0f};
    std::string detailText{};
    bool isError{false};
    float alpha{1.0f};
    bool visible{true};
};

struct Vec3EditDesc {
    std::string label{};
    glm::vec3 value{0.0f};
    float step{0.05f};
    glm::vec3* bind{nullptr};
    std::function<void(const glm::vec3&)> onChange{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct TreeNodeDesc {
    std::string label{};
    bool expanded{false};
    bool selected{false};
    std::function<void(bool)> onToggle{};
    std::function<void()> onSelect{};
    std::string tooltip{};
    bool enabled{true};
    bool visible{true};
};

struct MenuItemDesc {
    std::string label{};
    std::function<void()> onClick{};
    bool separator{false};
    bool enabled{true};
};

// --- Internal Retained Node Model ---

/**
 * @enum UiNodeKind
 * @brief Discriminator for retained UI tree nodes.
 */
enum class UiNodeKind : uint8_t {
    Window = 0,
    Panel,
    Section,
    Container,
    Group,
    ScrollArea,
    Label,
    Separator,
    Button,
    Checkbox,
    Toggle,
    Option,
    OptionGroup,
    Slider,
    Dropdown,
    ColorPicker,
    Progress,
    Sparkline,
    Badge,
    LoadingBanner,
    Dialog,
    TabBar,
    TabPage,
    TextInput,
    Vec3Edit,
    TreeNode,
    Image,
    Canvas,
    NineSlice,
    Viewport,
    VirtualList,
    Keybind,
    SplitView,
};

/**
 * @struct CachedText
 * @brief Cached HarfBuzz glyph quads shaped relative to `(0, 0)` for zero-cost idle/hover rendering.
 */
struct CachedText {
    std::string source{};
    std::string ellipsized{};
    uint32_t fontSlot{0};
    float maxWidth{-1.0f};
    float scale{0.0f};
    TextAlign align{TextAlign::Left};
    bool wordWrap{false};
    uint32_t maxLines{0};
    float lineHeightScale{1.0f};
    float letterSpacing{0.0f};
    bool richText{false};
    uint64_t atlasEpoch{0};
    glm::vec2 measuredSize{0.0f};
    std::vector<font::TextQuad> quads{};
    bool valid{false};

    void Invalidate() noexcept { valid = false; }
};

struct WindowData {
    std::string title{};
    CachedText titleCache{};
    float x{-1.0f};
    float y{16.0f};
    float width{310.0f};
    Anchor anchor{Anchor::Custom};
    bool draggable{true};
    glm::vec2 dragOffset{0.0f};
    bool manuallyMoved{false};
    UiRect headerRect{};
};

struct PanelData {
    std::string title{};
    CachedText titleCache{};
    float x{0.0f};
    float y{0.0f};
    float width{280.0f};
    float height{0.0f};
    Anchor anchor{Anchor::Custom};
    bool collapsible{false};
    bool open{true};
    bool frosted{true};
    bool showShadow{true};
    bool hoverable{true};
    bool standalone{false};
    bool resizable{false};
    bool accentBar{false};
    float padding{10.0f};
    float cornerRadius{-1.0f};
    glm::vec4 backgroundColor{0.0f};
    glm::vec4 borderColor{0.0f};
    UiRect headerRect{};
    UiRect resizeHandleRect{};
};

struct SectionData {
    std::string label{};
    CachedText labelCache{};
    bool open{true};
    UiRect headerRect{};
};

struct ContainerData {
    bool horizontal{false};
    uint32_t columns{2};
    float spacing{6.0f};
    float padding{6.0f};
    float width{0.0f};
    float height{0.0f};
    float itemWidth{0.0f};
    Align align{Align::Start};
    bool wrap{false};
    bool flex{false};
    JustifyContent justify{JustifyContent::Start};
    Align alignItems{Align::Stretch};
    bool showBackground{false};
    bool showBorder{false};
    bool hoverable{false};
    glm::vec4 backgroundColor{0.0f};
    glm::vec4 borderColor{0.0f};
    float cornerRadius{-1.0f};
};

struct GroupData {
    std::string label{};
    CachedText labelCache{};
    bool border{true};
    bool collapsible{false};
    bool open{true};
    UiRect headerRect{};
};

struct ScrollData {
    float maxHeight{200.0f};
    float scrollOffset{0.0f};
    float contentHeight{0.0f};
    UiRect effectiveClip{};
    UiRect trackRect{};
    UiRect thumbRect{};
    float thumbHoverMix{0.0f};
    bool thumbHovered{false};
};

struct LabelData {
    std::string text{};
    CachedText textCache{};
    glm::vec4 color{0.93f, 0.95f, 0.98f, 1.0f};
    TextStyle style{};
    glm::vec4 iconUvRect{0.0f};
    float iconSize{16.0f};
};

struct SeparatorData {
    uint8_t reserved{0};
};

struct ButtonData {
    std::string label{};
    CachedText labelCache{};
    std::function<void()> onClick{};
    glm::vec4 iconUvRect{0.0f};
    float iconSize{16.0f};
};

struct ImageData {
    glm::vec4 uvRect{0.0f, 0.0f, 1.0f, 1.0f};
    glm::vec2 size{24.0f, 24.0f};
    glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
};

struct CheckboxData {
    std::string label{};
    CachedText labelCache{};
    bool value{false};
    bool* bind{nullptr};
    std::function<void(bool)> onChange{};
    ToggleStyle style{ToggleStyle::PillSwitch};
    UiIcon icon{UiIcon::None};
    glm::vec4 onColor{0.0f};
    glm::vec4 offColor{0.0f};
};

struct ToggleData {
    std::string label{};
    std::string description{};
    CachedText labelCache{};
    CachedText descCache{};
    bool value{false};
    float anim{0.0f};
    bool* bind{nullptr};
    std::function<void(bool)> onChange{};
    ToggleStyle style{ToggleStyle::PillSwitch};
    UiIcon icon{UiIcon::None};
    glm::vec4 onColor{0.0f};
    glm::vec4 offColor{0.0f};
};

struct OptionData {
    std::string label{};
    CachedText labelCache{};
    bool selected{false};
    std::function<void()> onSelect{};
};

struct OptionGroupData {
    std::string label{};
    CachedText labelCache{};
    std::vector<std::string> options{};
    std::vector<CachedText> optionCaches{};
    size_t selectedIndex{0};
    bool horizontal{false};
    bool allowDeselect{false};
    bool multiSelect{false};
    size_t* bind{nullptr};
    std::function<void(size_t)> onChange{};
    std::vector<UiRect> itemRects{};
    std::vector<float> itemHoverMix{};
    std::vector<bool> multiSelected{};
    int hoveredOption{-1};
};

struct SliderData {
    std::string label{};
    CachedText labelCache{};
    CachedText valueCache{};
    std::string formattedValue{};
    float minVal{0.0f};
    float maxVal{1.0f};
    float step{0.0f};
    float value{0.0f};
    std::optional<float> defaultValue{};
    std::string format{"{:.2f}"};
    float* bind{nullptr};
    std::function<void(float)> onChange{};
    UiRect trackRect{};
};

struct DropdownData {
    std::string label{};
    CachedText labelCache{};
    CachedText currentCache{};
    std::vector<std::string> options{};
    std::vector<CachedText> optionCaches{};
    size_t selectedIndex{0};
    size_t* bind{nullptr};
    std::function<void(size_t)> onChange{};
    UiRect anchorRect{};
    float scrollOffset{0.0f};
};

struct ColorPickerData {
    std::string label{};
    CachedText labelCache{};
    glm::vec3 color{1.0f};
    glm::vec3 hsv{0.0f, 1.0f, 1.0f};
    glm::vec3* bind{nullptr};
    std::function<void(const glm::vec3&)> onChange{};
    UiRect swatchRect{};
    float swatchHoverMix{0.0f};
    bool swatchHovered{false};
};

struct ProgressData {
    std::string label{};
    CachedText labelCache{};
    float fraction{0.0f};
    float visualFraction{0.0f};
    std::string statusText{};
    CachedText statusCache{};
    CachedText pctCache{};
    std::string formattedPct{};
    ProgressTextMode textMode{ProgressTextMode::Percent};
    float height{18.0f};
    bool showStripes{false};
    bool smoothAnimation{true};
    glm::vec4 fillColor{0.0f};
    UiRect trackRect{};
};

struct SparklineData {
    std::string label{};
    CachedText labelCache{};
    CachedText readoutCache{};
    std::string formattedReadout{};
    std::vector<float> values{};
    float minVal{0.0f};
    float maxVal{0.0f};
    float height{40.0f};
    glm::vec4 lineColor{0.24f, 0.78f, 0.96f, 1.0f};
    UiRect boxRect{};
    float hoverSampleVal{0.0f};
};

struct BadgeData {
    float x{0.0f};
    float y{0.0f};
    std::string text{};
    CachedText textCache{};
    glm::vec4 accentColor{0.24f, 0.62f, 0.96f, 1.0f};
};

struct LoadingBannerData {
    std::string title{};
    std::string detailText{};
    CachedText titleCache{};
    CachedText detailCache{};
    float fraction{-1.0f};
    bool isError{false};
    float alpha{1.0f};
};

struct DialogData {
    std::string title{};
    CachedText titleCache{};
    bool modal{true};
    bool closeable{true};
    bool draggable{true};
    float width{420.0f};
    float maxHeight{0.0f};
    glm::vec2 dragOffset{0.0f};
    std::function<void()> onClose{};
    UiRect headerRect{};
    UiRect closeBtnRect{};
    bool closeBtnHovered{false};
    float closeBtnHoverMix{0.0f};
};

struct TabBarData {
    size_t activeTab{0};
    size_t* bind{nullptr};
    std::function<void(size_t)> onChange{};
    std::vector<UiRect> tabRects{};
    std::vector<float> tabHoverMix{};
    int hoveredTab{-1};
};

struct TabPageData {
    std::string label{};
    CachedText labelCache{};
};

struct TextInputData {
    std::string label{};
    CachedText labelCache{};
    std::string placeholder{};
    CachedText placeholderCache{};
    std::string text{};
    CachedText textCache{};
    std::string* bind{nullptr};
    std::function<void(std::string_view)> onChange{};
    std::function<void(std::string_view)> onSubmit{};
    bool searchBox{false};
    size_t maxLength{256};
    size_t cursorPos{0};
    bool selectAll{false};
    UiRect inputRect{};
    UiRect clearRect{};
    bool clearHovered{false};
};

struct Vec3EditData {
    std::string label{};
    CachedText labelCache{};
    glm::vec3 value{0.0f};
    float step{0.05f};
    glm::vec3* bind{nullptr};
    std::function<void(const glm::vec3&)> onChange{};
    std::array<UiRect, 3> axisRects{};
    std::array<CachedText, 3> axisCaches{};
    int hoveredAxis{-1};
};

struct TreeNodeData {
    std::string label{};
    CachedText labelCache{};
    bool expanded{false};
    bool selected{false};
    std::function<void(bool)> onToggle{};
    std::function<void()> onSelect{};
    UiRect headerRect{};
    UiRect chevronRect{};
};

struct CanvasData {
    float width{0.0f};
    float height{120.0f};
    bool showBackground{true};
    glm::vec4 backgroundColor{0.0f};
    glm::vec4 borderColor{0.0f};
    std::vector<CanvasCommand> commands{};
    std::function<void(std::vector<CanvasCommand>&, const UiRect&)> onPaint{};
};

struct NineSliceData {
    glm::vec2 size{120.0f, 48.0f};
    glm::vec4 uvRect{0.0f, 0.0f, 1.0f, 1.0f};
    UiEdges borderPx{8.0f, 8.0f, 8.0f, 8.0f};
    UiEdges uvBorder{0.25f, 0.25f, 0.25f, 0.25f};
    glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
};

struct ViewportData {
    float width{0.0f};
    float height{180.0f};
    rhi::TextureViewHandle textureView{};
    glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec4 borderColor{0.0f};
    float cornerRadius{4.0f};
    bool flipY{false};
    std::function<void(const UiRect&)> onClick{};
};

struct VirtualListData {
    size_t itemCount{0};
    float rowHeight{24.0f};
    float maxHeight{200.0f};
    float scrollOffset{0.0f};
    size_t selectedIndex{std::numeric_limits<size_t>::max()};
    int hoveredRow{-1};
    std::function<std::string(size_t index)> getLabel{};
    std::function<void(size_t index)> onSelect{};
    std::vector<CachedText> visibleRowCaches{};
    size_t firstVisibleRow{0};
    UiRect trackRect{};
    UiRect thumbRect{};
};

struct KeybindData {
    std::string label{};
    CachedText labelCache{};
    std::string bindingText{"None"};
    CachedText valueCache{};
    std::string* bind{nullptr};
    std::function<void(std::string_view)> onChange{};
    bool capturing{false};
    UiRect buttonRect{};
};

struct SplitViewData {
    bool horizontal{true};
    float ratio{0.5f};
    float minPaneSize{48.0f};
    float splitterThickness{6.0f};
    float width{0.0f};
    float height{240.0f};
    UiRect dividerRect{};
    bool dividerHovered{false};
};

struct ContextMenuState {
    bool open{false};
    float x{0.0f};
    float y{0.0f};
    std::vector<MenuItemDesc> items{};
    std::vector<CachedText> itemCaches{};
    std::vector<UiRect> itemRects{};
    UiRect popupRect{};
    int hoveredIndex{-1};
};

using NodePayload =
    std::variant<WindowData, PanelData, SectionData, ContainerData, GroupData, ScrollData, LabelData, SeparatorData,
                 ButtonData, CheckboxData, ToggleData, OptionData, OptionGroupData, SliderData, DropdownData,
                 ColorPickerData, ProgressData, SparklineData, BadgeData, LoadingBannerData, DialogData, TabBarData,
                 TabPageData, TextInputData, Vec3EditData, TreeNodeData, ImageData, CanvasData, NineSliceData,
                 ViewportData, VirtualListData, KeybindData, SplitViewData>;

/**
 * @struct UiNode
 * @brief Contiguous retained UI tree node stored inside `UiContext`'s `SlotPool`.
 */
struct UiNode {
    UiId id{};
    UiId parent{};
    UiId firstChild{};
    UiId lastChild{};
    UiId prevSibling{};
    UiId nextSibling{};

    UiNodeKind kind{UiNodeKind::Label};
    UiRect rect{};
    bool visible{true};
    bool enabled{true};
    bool effectiveEnabled{true};
    bool hoverEffects{true};
    bool hasExplicitFont{false};
    uint32_t fontSlot{0};
    uint32_t effectiveFontSlot{0};
    std::string tooltip{};
    std::string tag{};
    std::string styleClass{};
    UiSizeSpec widthSpec{UiSizeSpec::Auto()};
    UiSizeSpec heightSpec{UiSizeSpec::Auto()};
    UiEdges margin{};
    UiTransform2D transform{};
    int32_t zIndex{0};
    float flexGrow{0.0f};
    bool draggable{false};
    std::string dragType{};
    std::function<std::string()> onDragBegin{};
    std::function<bool(std::string_view dragType, std::string_view payload)> onDrop{};
    WidgetStyle styleOverride{};
    bool hasStyleOverride{false};
    std::function<void()> syncCallback{};
    float hoverMix{0.0f};
    bool hovered{false};
    float pulseTimer{0.0f};
    float pulseDuration{0.0f};
    float pulsePeak{1.0f};
    float shakeTimer{0.0f};
    float shakeDuration{0.0f};
    float shakeAmplitude{0.0f};
    UiDirtyFlags dirty{UiDirtyFlags::All};
    NodePayload payload{LabelData{}};
};

} // namespace bgl::ui

#endif // BGL_UI_UITYPES_HPP
