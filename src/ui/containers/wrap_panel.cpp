#include "ui/containers/wrap_panel.h"

#include <algorithm>

namespace wp {

namespace {

// Measure 和 Arrange 必须用同一套换行规则，否则量出来的行数和摆出来的不一致
// （表现为最后一行重叠或右侧留空）。所以两处共用这一个函数。
struct LineSlot {
    std::vector<Size> sizes;
    std::vector<f32> widths;
};

}  // namespace

Size WrapPanel::MeasureOverride(Size available) {
    const f32 availW = available.w > 0.0f ? available.w : 1.0e5f;
    const f32 innerW = std::max(0.0f, availW - padding * 2.0f);

    f32 lineW = 0.0f, lineH = 0.0f;
    f32 maxLineW = 0.0f, totalH = 0.0f;
    i32 lineCount = 0;

    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const Size probe = c->Measure(Size{ itemWidth > 0.0f ? itemWidth : innerW, 0.0f });
        const f32 w = itemWidth > 0.0f ? itemWidth : probe.w;
        const f32 h = itemHeight > 0.0f ? itemHeight : probe.h;

        // 这一行放得下吗？（行内已经有东西才算"放不下"，否则单项超宽也独占一行）
        if (lineW > 0.0f && lineW + spacing + w > innerW) {
            maxLineW = std::max(maxLineW, lineW);
            totalH += lineH + lineSpacing;
            lineW = 0.0f;
            lineH = 0.0f;
        } else if (lineW > 0.0f) {
            lineW += spacing;
        }
        lineW += w;
        lineH = std::max(lineH, h);
        ++lineCount;
    }
    if (lineCount > 0) {
        maxLineW = std::max(maxLineW, lineW);
        totalH += lineH;
    }

    return Size{ available.w > 0.0f ? available.w : maxLineW + padding * 2.0f,
                 height > 0.0f ? height : totalH + padding * 2.0f };
}

void WrapPanel::ArrangeOverride(Size finalSize) {
    const f32 innerW = std::max(0.0f, finalSize.w - padding * 2.0f);

    f32 x = absBounds.x + padding;
    f32 y = absBounds.y + padding;
    f32 lineH = 0.0f;
    bool lineHasItem = false;

    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const f32 w = itemWidth > 0.0f ? itemWidth : c->desiredSize.w;
        const f32 h = itemHeight > 0.0f ? itemHeight : c->desiredSize.h;

        if (lineHasItem && (x - (absBounds.x + padding)) + w > innerW) {
            x = absBounds.x + padding;
            y += lineH + lineSpacing;
            lineH = 0.0f;
            lineHasItem = false;
        }
        c->Arrange(Rect{ x, y, w, h });
        x += w + spacing;
        lineH = std::max(lineH, h);
        lineHasItem = true;
    }
}

void WrapPanel::Render(Painter& p) {
    RenderBackground(p);
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
}

WP_TYPE_BEGIN(WrapPanel, "WrapPanel", Element)
    WP_PROP(ti, WrapPanel, "padding", padding, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, WrapPanel, "spacing", spacing, wp::Value::From(6.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, WrapPanel, "lineSpacing", lineSpacing, wp::Value::From(6.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, WrapPanel, "itemWidth", itemWidth, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, WrapPanel, "itemHeight", itemHeight, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
WP_TYPE_END()

}  // namespace wp
