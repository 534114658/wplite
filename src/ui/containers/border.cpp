#include "ui/containers/border.h"

#include <algorithm>

namespace wp {

Size Border::MeasureOverride(Size available) {
    const f32 innerW = available.w > 0.0f ? std::max(0.0f, available.w - padding * 2.0f) : 0.0f;
    const f32 innerH = available.h > 0.0f ? std::max(0.0f, available.h - padding * 2.0f) : 1.0e6f;
    f32 w = 0.0f;
    f32 h = 0.0f;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const Size cs = c->Measure(Size{ innerW, innerH });
        w = std::max(w, cs.w);
        h = std::max(h, cs.h);
    }
    return Size{ (innerW > 0.0f ? innerW : w) + padding * 2.0f, h + padding * 2.0f };
}

void Border::ArrangeOverride(Size finalSize) {
    const Rect inner{ absBounds.x + padding, absBounds.y + padding, std::max(0.0f, finalSize.w - padding * 2.0f),
                      std::max(0.0f, finalSize.h - padding * 2.0f) };
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const f32 w = c->width > 0.0f ? c->width : inner.w;
        const f32 h = c->height > 0.0f ? c->height : inner.h;
        c->Arrange(Rect{ inner.x, inner.y, w, h });
    }
}

void Border::Render(Painter& p) {
    RenderBackground(p);
    const bool clip = cornerRadius > 0.5f;
    if (clip) p.PushRoundedClip(absBounds, cornerRadius);
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
    if (clip) p.PopClip();
}

WP_TYPE_BEGIN(Border, "Border", Element)
    WP_PROP(ti, Border, "padding", padding, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
WP_TYPE_END()

} // namespace wp
