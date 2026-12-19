#include "ui/containers/hstack.h"

#include <algorithm>

namespace wp {

void HStack::Distribute(Size total, f32& fixedW, i32& flexCount, f32& flexW) const {
    i32 visibleCount = 0;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        ++visibleCount;
    }
    const f32 gap = spacing * static_cast<f32>(std::max(0, visibleCount - 1));
    const f32 availW = std::max(0.0f, total.w - padding * 2.0f - gap);

    fixedW = 0.0f;
    flexCount = 0;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        if (c->width > 0.0f) fixedW += c->width;
        else ++flexCount;
    }
    const f32 remain = std::max(0.0f, availW - fixedW);
    flexW = flexCount > 0 ? remain / static_cast<f32>(flexCount) : 0.0f;
}

Size HStack::MeasureOverride(Size available) {
    f32 fixedW = 0.0f, flexW = 0.0f;
    i32 flexCount = 0;
    Distribute(Size{ available.w > 0.0f ? available.w : 100000.0f, 0.0f }, fixedW, flexCount, flexW);

    const f32 innerH = (available.h > 0.0f && available.h < 1.0e5f) ? std::max(0.0f, available.h - padding * 2.0f)
                                                                   : 0.0f;

    f32 totalW = 0.0f, maxH = 0.0f;
    i32 visibleCount = 0;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const f32 w = c->width > 0.0f ? c->width : flexW;
        const Size cs = c->Measure(Size{ w, innerH });
        totalW += w;
        maxH = std::max(maxH, cs.h);
        ++visibleCount;
    }
    if (visibleCount > 1) totalW += spacing * static_cast<f32>(visibleCount - 1);

    return Size{ available.w > 0.0f ? available.w : totalW + padding * 2.0f,
                 height > 0.0f ? height : maxH + padding * 2.0f };
}

void HStack::ArrangeOverride(Size finalSize) {
    f32 fixedW = 0.0f, flexW = 0.0f;
    i32 flexCount = 0;
    Distribute(finalSize, fixedW, flexCount, flexW);

    const f32 innerH = std::max(0.0f, finalSize.h - padding * 2.0f);

    f32 x = absBounds.x + padding;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const f32 w = c->width > 0.0f ? c->width : flexW;
        const f32 h = stretchHeight ? innerH : std::min(c->desiredSize.h, innerH > 0.0f ? innerH : c->desiredSize.h);
        c->Arrange(Rect{ x, absBounds.y + padding, w, std::max(h, c->desiredSize.h) });
        x += w + spacing;
    }
}

void HStack::Render(Painter& p) {
    RenderBackground(p);
    // Element::Render 默认空实现：容器必须自己遍历子元素
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
}

WP_TYPE_BEGIN(HStack, "HStack", Element)
    WP_PROP(ti, HStack, "padding", padding, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, HStack, "spacing", spacing, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, HStack, "stretchHeight", stretchHeight, wp::Value::From(true), wp::Prop_AffectsMeasure);
WP_TYPE_END()

} // namespace wp
