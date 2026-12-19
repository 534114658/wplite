#include "ui/containers/splitter.h"

#include <algorithm>

namespace wp {

namespace {
// 只有前两个可见子元素参与分割；多的忽略（见头文件里"为什么固定两个"）
void FirstTwo(Element& self, Element*& a, Element*& b) {
    a = nullptr;
    b = nullptr;
    for (auto& c : self.ownedChildren) {
        if (!c->visible) continue;
        if (!a) a = c.get();
        else if (!b) { b = c.get(); break; }
    }
}
}  // namespace

// 分隔条中心相对容器起点的偏移（沿分割轴）
f32 Splitter::BarPos(Size s) const {
    const f32 total = vertical ? s.h : s.w;
    const f32 usable = std::max(0.0f, total - thickness);
    // ratio 越界时钳到"两侧都留得住最小值"的范围
    f32 lo = minFirst, hi = std::max(minFirst, usable - minSecond);
    if (hi < lo) hi = lo;  // 容器太小：退化成最小值优先
    return std::clamp(usable * ratio, lo, hi);
}

Rect Splitter::BarRect() const {
    const Size s{ absBounds.w, absBounds.h };
    const f32 pos = absBounds.x + (vertical ? 0.0f : 0.0f);  // 占位，下面按轴算
    (void)pos;
    if (vertical) {
        const f32 usable = std::max(0.0f, s.h - thickness);
        const f32 lo = minFirst, hi = std::max(minFirst, usable - minSecond);
        const f32 y = absBounds.y + std::clamp(usable * ratio, lo, (hi < lo ? lo : hi));
        return Rect{ absBounds.x, y, s.w, thickness };
    }
    const f32 usable = std::max(0.0f, s.w - thickness);
    const f32 lo = minFirst, hi = std::max(minFirst, usable - minSecond);
    const f32 x = absBounds.x + std::clamp(usable * ratio, lo, (hi < lo ? lo : hi));
    return Rect{ x, absBounds.y, thickness, s.h };
}

Size Splitter::MeasureOverride(Size available) {
    Element *a = nullptr, *b = nullptr;
    FirstTwo(*this, a, b);
    const f32 availW = available.w > 0.0f ? available.w : 400.0f;
    const f32 availH = available.h > 0.0f ? available.h : 300.0f;
    const Size total{ availW, availH };
    const f32 pos = BarPos(total);

    Size sa{}, sb{};
    if (a) sa = a->Measure(vertical ? Size{ availW, std::max(0.0f, pos) } : Size{ std::max(0.0f, pos), availH });
    if (b)
        sb = b->Measure(vertical ? Size{ availW, std::max(0.0f, availH - pos - thickness) }
                                 : Size{ std::max(0.0f, availW - pos - thickness), availH });

    // 有显式 width/height 就用显式的（和 HStack/VStack 的语义一致）
    const f32 w = width > 0.0f ? width : (vertical ? std::max(sa.w, sb.w) : sa.w + sb.w + thickness);
    const f32 h = height > 0.0f ? height : (vertical ? sa.h + sb.h + thickness : std::max(sa.h, sb.h));
    return Size{ width > 0.0f ? width : (available.w > 0.0f ? available.w : w),
                 height > 0.0f ? height : (available.h > 0.0f ? available.h : h) };
}

void Splitter::ArrangeOverride(Size finalSize) {
    Element *a = nullptr, *b = nullptr;
    FirstTwo(*this, a, b);
    const f32 pos = BarPos(finalSize);

    if (vertical) {
        const f32 h1 = std::max(0.0f, pos);
        const f32 h2 = std::max(0.0f, finalSize.h - pos - thickness);
        if (a) a->Arrange(Rect{ absBounds.x, absBounds.y, finalSize.w, h1 });
        if (b) b->Arrange(Rect{ absBounds.x, absBounds.y + pos + thickness, finalSize.w, h2 });
    } else {
        const f32 w1 = std::max(0.0f, pos);
        const f32 w2 = std::max(0.0f, finalSize.w - pos - thickness);
        if (a) a->Arrange(Rect{ absBounds.x, absBounds.y, w1, finalSize.h });
        if (b) b->Arrange(Rect{ absBounds.x + pos + thickness, absBounds.y, w2, finalSize.h });
    }
}

void Splitter::Render(Painter& p) {
    RenderBackground(p);
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
    // 分隔条画在子元素之上（否则会被覆盖）
    const Rect bar = BarRect();
    p.FillRect(bar, (hoverBar_ || dragging_) ? barHoverColor : barColor);
}

bool Splitter::OnMouseDown(Point p) {
    // 命中范围比视觉厚度宽 3px：6px 的条按精确命中很难点中
    Rect bar = BarRect();
    if (vertical) {
        bar.y -= 3.0f;
        bar.h += 6.0f;
    } else {
        bar.x -= 3.0f;
        bar.w += 6.0f;
    }
    if (!bar.Contains(p)) return false;
    dragging_ = true;
    dragStartRatio_ = ratio;
    dragStartCoord_ = vertical ? p.y : p.x;
    return true;
}

void Splitter::OnMouseMove(Point p, bool) {
    if (!dragging_) {
        // hover 高亮：只在分隔条上亮
        Rect bar = BarRect();
        if (vertical) { bar.y -= 3.0f; bar.h += 6.0f; }
        else { bar.x -= 3.0f; bar.w += 6.0f; }
        const bool on = bar.Contains(p);
        if (on != hoverBar_) {
            hoverBar_ = on;
            InvalidateVisual();
        }
        return;
    }
    const f32 usable = std::max(1.0f, (vertical ? absBounds.h : absBounds.w) - thickness);
    const f32 delta = (vertical ? p.y : p.x) - dragStartCoord_;
    const f32 next = std::clamp(dragStartRatio_ + delta / usable, 0.0f, 1.0f);
    if (next != ratio) {
        ratio = next;
        // 走通知：InvalidateMeasure 会重排两个子元素（ArrangeOverride 用的是当前 ratio）
        OnPropertyChanged("ratio");
        InvalidateMeasure();
    }
}

void Splitter::OnMouseUp(Point) { dragging_ = false; }

bool Splitter::WantsHandCursor(Point p) const {
    Rect bar = BarRect();
    if (vertical) { bar.y -= 3.0f; bar.h += 6.0f; }
    else { bar.x -= 3.0f; bar.w += 6.0f; }
    return bar.Contains(p);
}

WP_TYPE_BEGIN(Splitter, "Splitter", Element)
    WP_PROP(ti, Splitter, "ratio", ratio, wp::Value::From(0.5f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Splitter, "vertical", vertical, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Splitter, "thickness", thickness, wp::Value::From(6.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Splitter, "minFirst", minFirst, wp::Value::From(40.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Splitter, "minSecond", minSecond, wp::Value::From(40.0f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, Splitter, "barColor", barColor, ThemeToken::CardBorder, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Splitter, "barHoverColor", barHoverColor, ThemeToken::ChipHover, wp::Prop_AffectsRender);
WP_TYPE_END()

}  // namespace wp
