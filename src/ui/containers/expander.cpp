#include "ui/containers/expander.h"

#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

void Expander::SetExpanded(bool v, bool notify) {
    if (expanded == v) return;
    expanded = v;
    InvalidateMeasure();
    InvalidateVisual();
    if (notify) {
        OnPropertyChanged("expanded");
        if (onToggle) {
            auto cb = onToggle;   // 回调里可能销毁本控件（整树重建），先拷一份
            cb(expanded);
        }
    }
}

void Expander::Toggle() { SetExpanded(!expanded); }

bool Expander::HoverHeader(Point p) const {
    return absBounds.Contains(p) && p.y <= absBounds.y + headerHeight;
}

Size Expander::MeasureOverride(Size available) {
    const f32 w = available.w > 0.0f ? available.w : 0.0f;
    f32 h = headerHeight;
    if (expanded) {
        const f32 innerW = w > 0.0f ? std::max(0.0f, w - indent) : 0.0f;
        bool first = true;
        for (auto& c : ownedChildren) {
            if (!c->visible) continue;
            const Size cs = c->Measure(Size{ innerW, 1.0e6f });
            if (!first) h += spacing;
            h += cs.h;
            first = false;
        }
    }
    if (w <= 0.0f) {
        // 无宽度上界：给个头部的自然宽度
        auto l = ui::MakeText(caption, fontSize, false, 0.0f);
        const f32 cw = l ? l->GetSize().w : 0.0f;
        return Size{ cw + 30.0f, h };
    }
    return Size{ w, h };
}

void Expander::ArrangeOverride(Size finalSize) {
    if (!expanded) return;
    const f32 innerW = std::max(0.0f, finalSize.w - indent);
    f32 y = absBounds.y + headerHeight;
    bool first = true;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        if (!first) y += spacing;
        const f32 ch = c->desiredSize.h;
        c->Arrange(Rect{ absBounds.x + indent, y, c->width > 0.0f ? c->width : innerW, ch });
        y += ch;
        first = false;
    }
}

void Expander::Render(Painter& p) {
    RenderBackground(p);

    // 头部：悬停淡底 + 三角箭头 + 标题
    const Rect header{ absBounds.x, absBounds.y, absBounds.w, std::min(headerHeight, absBounds.h) };
    if (hovered_) {
        Color hb = hoverBackground;
        hb.a = 0.55f;
        p.FillRoundRect(header, 4.0f, hb);
    }
    const f32 cy = header.y + header.h * 0.5f;
    const f32 ax = header.x + 8.0f;
    const f32 s = 4.0f;   // 三角形半高/半宽
    Color arrowCol = foreground;
    arrowCol.a *= arrowColorAlpha;
    if (expanded) {
        // 向下三角（▼）
        p.FillPolygon({ Point{ ax, cy - s * 0.7f }, Point{ ax + s * 2.0f, cy - s * 0.7f }, Point{ ax + s, cy + s } },
                      arrowCol);
    } else {
        // 向右三角（▶）
        p.FillPolygon({ Point{ ax + s * 0.3f, cy - s }, Point{ ax + s * 0.3f, cy + s }, Point{ ax + s * 1.9f, cy } },
                      arrowCol);
    }
    if (!caption.empty()) {
        auto lay = ui::MakeText(caption, fontSize, false, 0.0f);
        if (lay) {
            const Rect tr{ ax + s * 2.0f + 6.0f, header.y, std::max(0.0f, header.Right() - (ax + s * 2.0f + 8.0f)),
                           header.h };
            p.DrawText(*lay, tr, foreground, HAlign::Left, VAlign::Middle);
        }
    }

    if (!expanded) return;
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
}

bool Expander::OnMouseDown(Point p) {
    if (!HoverHeader(p)) return false;
    pressed_ = true;
    InvalidateVisual();
    return true;
}

void Expander::OnMouseMove(Point p, bool dragging) {
    if (dragging) return;
    const bool h = HoverHeader(p);
    if (h != hovered_) {
        hovered_ = h;
        InvalidateVisual();
    }
}

void Expander::OnMouseLeave() {
    if (hovered_) {
        hovered_ = false;
        InvalidateVisual();
    }
}

void Expander::OnMouseUp(Point p) {
    if (!pressed_) return;
    pressed_ = false;
    InvalidateVisual();
    if (HoverHeader(p)) Toggle();
}

bool Expander::WantsHandCursor(Point p) const { return HoverHeader(p); }

WP_TYPE_BEGIN(Expander, "Expander", Element)
    WP_PROP(ti, Expander, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Expander, "expanded", expanded, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Expander, "headerHeight", headerHeight, wp::Value::From(28.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Expander, "indent", indent, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Expander, "spacing", spacing, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Expander, "fontSize", fontSize, wp::Value::From(13.5f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, Expander, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Expander, "hoverBackground", hoverBackground, ThemeToken::ChipBg, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
