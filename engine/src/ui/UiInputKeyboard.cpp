/**
 * @file UiInputKeyboard.cpp
 * @brief Keyboard focus traversal, shortcut dispatch, and text-input editing.
 */
#include "ui/UiContext.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bgl::ui {

namespace {

[[nodiscard]] bool IsNodeFocusable(UiNodeKind k) noexcept {
    return k == UiNodeKind::Button || k == UiNodeKind::Checkbox || k == UiNodeKind::Toggle ||
           k == UiNodeKind::Option || k == UiNodeKind::OptionGroup || k == UiNodeKind::Slider ||
           k == UiNodeKind::Dropdown || k == UiNodeKind::ColorPicker || k == UiNodeKind::Section ||
           k == UiNodeKind::TabBar || k == UiNodeKind::TextInput || k == UiNodeKind::Keybind;
}

void CollectScopeFocusables(const UiContext& ctx, UiId nodeId, std::vector<UiId>& out) {
    const UiNode* n{ctx.GetNode(nodeId)};
    if (!n || !n->visible || !n->effectiveEnabled) {
        return;
    }
    if (IsNodeFocusable(n->kind)) {
        out.push_back(nodeId);
    }
    if (const auto* s = std::get_if<SectionData>(&n->payload); s && !s->open) {
        return;
    }
    if (const auto* p = std::get_if<PanelData>(&n->payload); p && !p->open) {
        return;
    }
    if (const auto* g = std::get_if<GroupData>(&n->payload); g && !g->open) {
        return;
    }
    UiId ch{n->firstChild};
    while (ch.IsValid()) {
        CollectScopeFocusables(ctx, ch, out);
        const UiNode* c{ctx.GetNode(ch)};
        ch = c ? c->nextSibling : UiId{};
    }
}

[[nodiscard]] std::string ResolveCapturedKeyName(const UiInputState& input) {
    if (!input.capturedKeyName.empty()) {
        return input.capturedKeyName;
    }
    if (input.spacePressed) {
        return "Space";
    }
    if (input.enterPressed) {
        return "Enter";
    }
    if (input.tabPressed) {
        return "Tab";
    }
    if (input.backspacePressed) {
        return "Backspace";
    }
    if (input.deletePressed) {
        return "Delete";
    }
    if (input.leftPressed) {
        return "Left";
    }
    if (input.rightPressed) {
        return "Right";
    }
    if (!input.textInputUtf8.empty()) {
        std::string s{input.textInputUtf8};
        if (s.size() == 1u && s[0] >= 'a' && s[0] <= 'z') {
            s[0] = static_cast<char>(s[0] - ('a' - 'A'));
        }
        return s;
    }
    return {};
}

} // namespace

void UiContext::SetUiScale(float scale) noexcept {
    const float clamped{std::isfinite(scale) ? std::clamp(scale, 0.5f, 2.5f) : 1.0f};
    if (std::abs(style_.uiScale - clamped) > 1e-4f) {
        style_.uiScale = clamped;
        MarkAllTextDirty();
        layoutDirty_ = true;
        geometryDirty_ = true;
    }
}

void UiContext::SetSafeAreaInsets(const UiEdges& insets) noexcept {
    style_.safeAreaInsets = insets;
    layoutDirty_ = true;
    geometryDirty_ = true;
}

bool UiContext::MoveFocus(int delta) noexcept {
    std::vector<UiId> focusables;
    UiId modalDialogRoot{};
    for (auto it{topLevelRoots_.rbegin()}; it != topLevelRoots_.rend(); ++it) {
        const UiNode* r{GetNode(*it)};
        if (r && r->visible && r->kind == UiNodeKind::Dialog && std::get<DialogData>(r->payload).modal) {
            modalDialogRoot = *it;
            break;
        }
    }

    const UiId scopeRoot{ActiveFocusScope()};
    if (scopeRoot.IsValid()) {
        CollectScopeFocusables(*this, scopeRoot, focusables);
    } else if (modalDialogRoot.IsValid()) {
        CollectScopeFocusables(*this, modalDialogRoot, focusables);
    } else {
        for (auto it{topLevelRoots_.rbegin()}; it != topLevelRoots_.rend(); ++it) {
            const UiNode* r{GetNode(*it)};
            if (r && r->visible && r->kind != UiNodeKind::Badge && r->kind != UiNodeKind::LoadingBanner) {
                CollectScopeFocusables(*this, *it, focusables);
                if (!focusables.empty()) {
                    break;
                }
            }
        }
    }

    if (focusables.empty()) {
        return false;
    }

    auto curIt{std::find(focusables.begin(), focusables.end(), focusedWidgetId_)};
    if (curIt == focusables.end()) {
        focusedWidgetId_ = (delta < 0) ? focusables.back() : focusables.front();
    } else {
        const size_t n{focusables.size()};
        const ptrdiff_t curIdx{std::distance(focusables.begin(), curIt)};
        const ptrdiff_t step{static_cast<ptrdiff_t>(delta)};
        const ptrdiff_t wrapped{((curIdx + step) % static_cast<ptrdiff_t>(n) + static_cast<ptrdiff_t>(n)) %
                                static_cast<ptrdiff_t>(n)};
        focusedWidgetId_ = focusables[static_cast<size_t>(wrapped)];
    }
    focusRingVisible_ = true;
    geometryDirty_ = true;
    return true;
}

void UiContext::PushFocusScope(UiId scopeRootId) {
    if (scopeRootId.IsValid() && GetNode(scopeRootId)) {
        focusScopeStack_.push_back(scopeRootId);
        (void)MoveFocus(1);
    }
}

void UiContext::PopFocusScope() {
    if (!focusScopeStack_.empty()) {
        focusScopeStack_.pop_back();
        (void)MoveFocus(1);
    }
}

UiId UiContext::ActiveFocusScope() const noexcept {
    for (auto it{focusScopeStack_.rbegin()}; it != focusScopeStack_.rend(); ++it) {
        if (const UiNode* n{GetNode(*it)}; n && n->visible) {
            return *it;
        }
    }
    return {};
}

bool UiContext::MoveFocusSpatial(FocusDirection dir) noexcept {
    std::vector<UiId> focusables;
    if (const UiId scopeRoot{ActiveFocusScope()}; scopeRoot.IsValid()) {
        CollectScopeFocusables(*this, scopeRoot, focusables);
    } else {
        for (auto it{topLevelRoots_.rbegin()}; it != topLevelRoots_.rend(); ++it) {
            const UiNode* r{GetNode(*it)};
            if (r && r->visible && r->kind != UiNodeKind::Badge && r->kind != UiNodeKind::LoadingBanner) {
                CollectScopeFocusables(*this, *it, focusables);
                if (!focusables.empty()) {
                    break;
                }
            }
        }
    }
    if (focusables.empty()) {
        return false;
    }

    const UiNode* curNode{GetNode(focusedWidgetId_)};
    if (!curNode || std::find(focusables.begin(), focusables.end(), focusedWidgetId_) == focusables.end()) {
        focusedWidgetId_ = focusables.front();
        focusRingVisible_ = true;
        geometryDirty_ = true;
        return true;
    }

    const glm::vec2 curCenter{curNode->rect.x + curNode->rect.w * 0.5f, curNode->rect.y + curNode->rect.h * 0.5f};
    UiId bestId{};
    float bestScore{1e30f};

    for (const UiId cid : focusables) {
        if (cid == focusedWidgetId_) {
            continue;
        }
        const UiNode* cand{GetNode(cid)};
        const glm::vec2 candCenter{cand->rect.x + cand->rect.w * 0.5f, cand->rect.y + cand->rect.h * 0.5f};
        const glm::vec2 d{candCenter - curCenter};

        float mainDist{0.0f};
        float crossDist{0.0f};
        bool inCone{false};
        switch (dir) {
        case FocusDirection::Up:
            inCone = d.y < -1.0f;
            mainDist = -d.y;
            crossDist = std::abs(d.x);
            break;
        case FocusDirection::Down:
            inCone = d.y > 1.0f;
            mainDist = d.y;
            crossDist = std::abs(d.x);
            break;
        case FocusDirection::Left:
            inCone = d.x < -1.0f;
            mainDist = -d.x;
            crossDist = std::abs(d.y);
            break;
        case FocusDirection::Right:
            inCone = d.x > 1.0f;
            mainDist = d.x;
            crossDist = std::abs(d.y);
            break;
        }
        if (!inCone) {
            continue;
        }
        const float score{mainDist + 2.5f * crossDist};
        if (score < bestScore) {
            bestScore = score;
            bestId = cid;
        }
    }

    if (!bestId.IsValid()) {
        return false;
    }
    focusedWidgetId_ = bestId;
    focusRingVisible_ = true;
    geometryDirty_ = true;
    return true;
}

bool UiContext::ActivateFocused() {
    if (!focusedWidgetId_.IsValid()) {
        return false;
    }
    UiNode* focused{GetNode(focusedWidgetId_)};
    if (!focused || !focused->visible || !focused->effectiveEnabled) {
        return false;
    }
    if (auto* b = std::get_if<ButtonData>(&focused->payload)) {
        if (b->onClick) {
            b->onClick();
        }
        return true;
    }
    if (auto* cb = std::get_if<CheckboxData>(&focused->payload)) {
        cb->value = !cb->value;
        if (cb->bind) {
            *cb->bind = cb->value;
        }
        geometryDirty_ = true;
        if (cb->onChange) {
            cb->onChange(cb->value);
        }
        return true;
    }
    if (auto* tg = std::get_if<ToggleData>(&focused->payload)) {
        tg->value = !tg->value;
        if (tg->bind) {
            *tg->bind = tg->value;
        }
        geometryDirty_ = true;
        if (tg->onChange) {
            tg->onChange(tg->value);
        }
        return true;
    }
    if (auto* o = std::get_if<OptionData>(&focused->payload)) {
        o->selected = true;
        geometryDirty_ = true;
        if (o->onSelect) {
            o->onSelect();
        }
        return true;
    }
    if (auto* s = std::get_if<SectionData>(&focused->payload)) {
        s->open = !s->open;
        MarkDirty(focusedWidgetId_, UiDirtyFlags::Layout | UiDirtyFlags::Geometry);
        return true;
    }
    return false;
}

void UiContext::ProcessKeyboardNavigation(const UiInputState& input) {
    if (activeKeybindId_.IsValid()) {
        UiNode* kbNode{GetNode(activeKeybindId_)};
        if (!kbNode || kbNode->kind != UiNodeKind::Keybind || !kbNode->visible || !kbNode->effectiveEnabled) {
            activeKeybindId_ = {};
        } else {
            auto& kb{std::get<KeybindData>(kbNode->payload)};
            if (input.escapePressed) {
                kb.capturing = false;
                MarkDirty(activeKeybindId_, UiDirtyFlags::Text | UiDirtyFlags::Geometry);
                activeKeybindId_ = {};
                return;
            }
            const std::string captured{ResolveCapturedKeyName(input)};
            if (!captured.empty()) {
                kb.capturing = false;
                kb.bindingText = captured;
                if (kb.bind) {
                    *kb.bind = captured;
                }
                MarkDirty(activeKeybindId_, UiDirtyFlags::Text | UiDirtyFlags::Geometry);
                const auto cb{kb.onChange};
                activeKeybindId_ = {};
                if (cb) {
                    cb(captured);
                }
                return;
            }
            return;
        }
    }

    if (input.tabPressed) {
        (void)MoveFocus(input.shiftHeld ? -1 : 1);
    }
    if (input.navUpPressed) {
        (void)MoveFocusSpatial(FocusDirection::Up);
    } else if (input.navDownPressed) {
        (void)MoveFocusSpatial(FocusDirection::Down);
    } else if (input.navLeftPressed) {
        (void)MoveFocusSpatial(FocusDirection::Left);
    } else if (input.navRightPressed) {
        (void)MoveFocusSpatial(FocusDirection::Right);
    }
    if (input.navCancelPressed && !focusScopeStack_.empty()) {
        PopFocusScope();
        return;
    }

    if (!focusedWidgetId_.IsValid()) {
        return;
    }
    UiNode* focused{GetNode(focusedWidgetId_)};
    if (!focused || !focused->visible || !focused->effectiveEnabled) {
        focusedWidgetId_ = {};
        focusRingVisible_ = false;
        return;
    }

    if (input.spacePressed || input.enterPressed || input.navConfirmPressed) {
        (void)ActivateFocused();
    }

    if (input.leftPressed || input.rightPressed) {
        const float dir{input.rightPressed ? 1.0f : -1.0f};
        if (auto* sl = std::get_if<SliderData>(&focused->payload)) {
            const float step{(sl->step > 0.0f) ? sl->step : (sl->maxVal - sl->minVal) * 0.05f};
            ApplySliderValue(focusedWidgetId_, *sl, sl->value + dir * step);
        } else if (auto* og = std::get_if<OptionGroupData>(&focused->payload); !og->options.empty()) {
            const size_t n{og->options.size()};
            const size_t cur{(og->selectedIndex < n) ? og->selectedIndex : 0u};
            const size_t next{input.rightPressed ? ((cur + 1) % n) : ((cur == 0) ? (n - 1) : (cur - 1))};
            og->selectedIndex = next;
            if (og->bind) {
                *og->bind = next;
            }
            geometryDirty_ = true;
            if (og->onChange) {
                og->onChange(next);
            }
        } else if (auto* tb = std::get_if<TabBarData>(&focused->payload); !tb->tabRects.empty()) {
            const size_t n{tb->tabRects.size()};
            const size_t cur{(tb->activeTab < n) ? tb->activeTab : 0u};
            const size_t next{input.rightPressed ? ((cur + 1) % n) : ((cur == 0) ? (n - 1) : (cur - 1))};
            if (tb->activeTab != next) {
                tb->activeTab = next;
                if (tb->bind) {
                    *tb->bind = next;
                }
                MarkDirty(focusedWidgetId_, UiDirtyFlags::Layout | UiDirtyFlags::Geometry);
                if (tb->onChange) {
                    tb->onChange(next);
                }
            }
        }
    }

    if (auto* ti = std::get_if<TextInputData>(&focused->payload)) {
        bool textChanged{false};
        bool caretMoved{false};
        auto insertUtf8 = [&](std::string_view ins) {
            if (ins.empty()) {
                return;
            }
            if (ti->selectAll) {
                ti->text.clear();
                ti->cursorPos = 0;
                ti->selectAll = false;
            }
            const size_t room{(ti->maxLength > ti->text.size()) ? (ti->maxLength - ti->text.size()) : 0u};
            const std::string_view clipped{ins.substr(0, room)};
            if (!clipped.empty()) {
                ti->cursorPos = std::min(ti->cursorPos, ti->text.size());
                ti->text.insert(ti->cursorPos, clipped);
                ti->cursorPos += clipped.size();
                textChanged = true;
            }
        };

        if (!input.textInputUtf8.empty()) {
            insertUtf8(input.textInputUtf8);
        }
        std::string pasteStr{input.pasteTextUtf8};
        if (pasteStr.empty() && input.selectAllPressed) {
            ti->selectAll = true;
            caretMoved = true;
        }
        if (!pasteStr.empty()) {
            insertUtf8(pasteStr);
        }
        if (input.copyPressed && setClipboard_) {
            setClipboard_(ti->text);
        }
        if (input.cutPressed) {
            if (setClipboard_) {
                setClipboard_(ti->text);
            }
            if (!ti->text.empty()) {
                ti->text.clear();
                ti->cursorPos = 0;
                ti->selectAll = false;
                textChanged = true;
            }
        }
        if (input.backspacePressed) {
            if (ti->selectAll) {
                ti->text.clear();
                ti->cursorPos = 0;
                ti->selectAll = false;
                textChanged = true;
            } else if (ti->cursorPos > 0) {
                const size_t prev{PrevUtf8Offset(ti->text, ti->cursorPos)};
                ti->text.erase(prev, ti->cursorPos - prev);
                ti->cursorPos = prev;
                textChanged = true;
            }
        }
        if (input.deletePressed) {
            if (ti->selectAll) {
                ti->text.clear();
                ti->cursorPos = 0;
                ti->selectAll = false;
                textChanged = true;
            } else if (ti->cursorPos < ti->text.size()) {
                const size_t next{NextUtf8Offset(ti->text, ti->cursorPos)};
                ti->text.erase(ti->cursorPos, next - ti->cursorPos);
                textChanged = true;
            }
        }
        if (input.leftPressed) {
            ti->selectAll = false;
            ti->cursorPos = PrevUtf8Offset(ti->text, ti->cursorPos);
            caretMoved = true;
        }
        if (input.rightPressed) {
            ti->selectAll = false;
            ti->cursorPos = NextUtf8Offset(ti->text, ti->cursorPos);
            caretMoved = true;
        }
        if (input.homePressed) {
            ti->selectAll = false;
            ti->cursorPos = 0;
            caretMoved = true;
        }
        if (input.endPressed) {
            ti->selectAll = false;
            ti->cursorPos = ti->text.size();
            caretMoved = true;
        }
        if (textChanged) {
            if (ti->bind) {
                *ti->bind = ti->text;
            }
            ti->textCache.Invalidate();
            caretVisible_ = true;
            caretBlinkTimer_ = 0.0f;
            MarkDirty(focusedWidgetId_, UiDirtyFlags::Text | UiDirtyFlags::Geometry);
            if (ti->onChange) {
                ti->onChange(ti->text);
            }
        } else if (caretMoved) {
            caretVisible_ = true;
            caretBlinkTimer_ = 0.0f;
            geometryDirty_ = true;
        }
        if (input.enterPressed && ti->onSubmit) {
            auto submitCb{ti->onSubmit};
            const std::string textCopy{ti->text};
            submitCb(textCopy);
        }
    }
}

} // namespace bgl::ui
