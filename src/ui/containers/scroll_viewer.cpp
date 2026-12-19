#include "ui/containers/scroll_viewer.h"

#include <algorithm>

namespace wp {

namespace {
constexpr f32 kBarWidth = 8.0f;
constexpr f32 kWheelStep = 64.0f; // 一格滚轮滚多少 DIP
} // namespace

Rect ScrollViewer::ViewportRect() const { return absBounds; }

f32 ScrollViewer::MaxScroll() const {
    return std::max(0.0f, contentHeight_ + padding * 2.0f - absBounds.h);
}

void ScrollViewer::ClampScroll() { scrollOffset_ = std::clamp(scrollOffset_, 0.0f, MaxScroll()); }

void ScrollViewer::ScrollBy(f32 dy) {
    const f32 before = scrollOffset_;
    scrollOffset_ += dy;
    ClampScroll();
    if (scrollOffset_ != before) {
        InvalidateMeasure(); // 子元素位置变了，需要重排
        InvalidateVisual();
    }
}

Size ScrollViewer::MeasureOverride(Size available) {
    const f32 reserved = showScrollbar ? kBarWidth : 0.0f;
    const f32 innerW = available.w > 0.0f ? std::max(0.0f, available.w - padding * 2.0f - reserved) : 0.0f;

    f32 contentH = 0.0f;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        contentH += c->Measure(Size{ innerW, 1.0e6f }).h;
    }
    contentHeight_ = contentH;

    // 视口高度：显式 height > 父上界（合理范围）> 内容高度
    f32 viewportH = contentH;
    if (height > 0.0f) {
        viewportH = height;
    } else if (available.h > 0.0f && available.h < 1.0e5f) {
        viewportH = available.h;
    }

    ClampScroll();
    return Size{ available.w > 0.0f ? available.w : innerW + padding * 2.0f, viewportH };
}

void ScrollViewer::ArrangeOverride(Size finalSize) {
    ClampScroll();

    const f32 reserved = (showScrollbar && MaxScroll() > 0.0f) ? kBarWidth : 0.0f;
    const f32 innerW = std::max(0.0f, finalSize.w - padding * 2.0f - reserved);

    f32 y = absBounds.y + padding - scrollOffset_;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        c->Arrange(Rect{ absBounds.x + padding, y, innerW, c->desiredSize.h });
        y += c->desiredSize.h;
    }
}

bool ScrollViewer::OnMouseWheel(Point, i32 delta) {
    if (MaxScroll() <= 0.0f) return false; // 没得滚，交给上层
    ScrollBy(-delta / 120.0f * kWheelStep);
    return true;
}

void ScrollViewer::Render(Painter& p) {
    const Rect vp = ViewportRect();

    // 裁剪是必需的：不做的话滚出去的元素会画到别的区域上
    p.PushClip(vp);
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        // 告诉子元素"你看得见的地方是这一块"：自绘的长列表据此跳过屏幕外的行。
        // 每个子元素都设，不只是列表 —— 未来别的自绘控件（虚拟化网格）也要用。
        c->visibleRect = vp;
        c->Render(p);
        c->visibleRect = Rect{};
    }
    p.PopClip();

    const f32 maxScroll = MaxScroll();
    if (!showScrollbar || maxScroll <= 0.0f) return;

    const Rect track{ vp.Right() - kBarWidth + 1.0f, vp.y + 2.0f, kBarWidth - 2.0f, vp.h - 4.0f };
    p.FillRoundRect(track, (kBarWidth - 2.0f) * 0.5f, trackColor.WithAlpha(0.30f));

    const f32 total = contentHeight_ + padding * 2.0f;
    const f32 ratio = std::clamp(vp.h / std::max(1.0f, total), 0.08f, 1.0f);
    const f32 thumbH = track.h * ratio;
    const f32 travel = track.h - thumbH;
    const f32 t = maxScroll > 0.0f ? scrollOffset_ / maxScroll : 0.0f;
    p.FillRoundRect(Rect{ track.x, track.y + travel * t, track.w, thumbH }, track.w * 0.5f,
                    thumbColor.WithAlpha(0.65f));
}

WP_TYPE_BEGIN(ScrollViewer, "ScrollViewer", Element)
    WP_PROP(ti, ScrollViewer, "padding", padding, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, ScrollViewer, "showScrollbar", showScrollbar, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ScrollViewer, "thumbColor", thumbColor, ThemeToken::TextMuted, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ScrollViewer, "trackColor", trackColor, ThemeToken::Track, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
