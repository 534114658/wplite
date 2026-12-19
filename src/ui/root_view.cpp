#include "ui/root_view.h"

#include "theme/theme.h"

namespace wp {

Size RootView::MeasureOverride(Size available) {
    for (auto& c : ownedChildren) {
        if (c->visible) c->Measure(available);
    }
    if (available.w > 0.0f && available.h > 0.0f) return available;
    return Size{ 640.0f, 480.0f };
}

void RootView::ArrangeOverride(Size finalSize) {
    for (auto& c : ownedChildren) {
        if (c->visible) c->Arrange(Rect{ absBounds.x, absBounds.y, finalSize.w, finalSize.h });
    }
}

void RootView::Render(Painter& p) {
    p.FillRect(absBounds, background);
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
}

// 标签名仍是 "Window" —— layout.xml 不用改一个字
WP_TYPE_BEGIN(RootView, "Window", Element)
    WP_PROP(ti, RootView, "title", title, wp::Value::From(std::string("WpfLite")), wp::Prop_None);
    WP_PROP_THEME(ti, RootView, "background", background, ThemeToken::WindowBg, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
