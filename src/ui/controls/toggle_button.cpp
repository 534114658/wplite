#include "ui/controls/toggle_button.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

void ToggleButton::SetChecked(bool v, bool notify) {
    if (checked == v) return;
    checked = v;
    InvalidateVisual();
    if (notify) {
        OnPropertyChanged("checked");
        if (onToggled) {
            auto cb = onToggled;
            cb(checked);
        }
    }
}

Size ToggleButton::MeasureOverride(Size available) {
    auto l = ui::MakeText(text, fontSize, false, 0.0f);
    const f32 tw = l ? l->GetSize().w : 0.0f;
    const f32 w = width > 0.0f ? width : tw + 24.0f;
    const f32 h = height > 0.0f ? height : 30.0f;
    return Size{ available.w > 0.0f ? std::min(available.w, w) : w, h };
}

void ToggleButton::Render(Painter& p) {
    Color bg = checked ? checkedBackground : background;
    Color fg = checked ? checkedForeground : foreground;
    if (!enabled) {
        bg = bg.WithAlpha(bg.a * 0.45f);
        fg = fg.WithAlpha(fg.a * 0.45f);
    } else if (pressed_) {
        bg = StateTint(bg, 0.26f, 0.16f);
    } else if (hovered_) {
        bg = StateTint(bg, 0.14f, 0.08f);
    }
    p.FillRoundRect(absBounds, 6.0f, bg);
    p.StrokeRoundRect(absBounds, 6.0f, checked ? checkedForeground.WithAlpha(0.55f) : theme::Tok(ThemeToken::CardBorder), 1.0f);
    if (!text.empty()) {
        auto l = ui::MakeText(text, fontSize, false, 0.0f);
        if (l) p.DrawText(*l, absBounds, fg, HAlign::Center, VAlign::Middle);
    }
}

bool ToggleButton::OnMouseDown(Point) {
    if (!enabled) return false;
    pressed_ = true;
    SetVisualState("pressed");
    InvalidateVisual();
    return true;
}

void ToggleButton::OnMouseMove(Point p, bool dragging) {
    if (!enabled) return;
    if (dragging) return;
    const bool h = absBounds.Contains(p);
    if (h != hovered_) {
        hovered_ = h;
        SetVisualState(h ? "hover" : "");
        InvalidateVisual();
    }
}

void ToggleButton::OnMouseLeave() {
    if (hovered_) {
        hovered_ = false;
        SetVisualState("");
        InvalidateVisual();
    }
}

void ToggleButton::OnMouseUp(Point p) {
    if (!pressed_) return;
    pressed_ = false;
    SetVisualState(hovered_ ? "hover" : "");
    InvalidateVisual();
    if (enabled && absBounds.Contains(p)) SetChecked(!checked, true);
}

bool ToggleButton::WantsHandCursor(Point) const { return enabled; }

WP_TYPE_BEGIN(ToggleButton, "ToggleButton", Element)
    WP_PROP(ti, ToggleButton, "text", text, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, ToggleButton, "checked", checked, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP(ti, ToggleButton, "enabled", enabled, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP(ti, ToggleButton, "fontSize", fontSize, wp::Value::From(13.0f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, ToggleButton, "background", background, ThemeToken::ChipBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ToggleButton, "checkedBackground", checkedBackground, ThemeToken::SelectedBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ToggleButton, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ToggleButton, "checkedForeground", checkedForeground, ThemeToken::AccentText, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
