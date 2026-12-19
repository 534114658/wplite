#include "ui/controls/separator.h"

#include "theme/theme.h"

namespace wp {

Size Separator::MeasureOverride(Size available) {
    return Size{ available.w > 0.0f ? available.w : 0.0f, 1.0f };
}

void Separator::Render(Painter& p) {
    p.FillRect(Rect{ absBounds.x, absBounds.y, absBounds.w, 1.0f }, color);
}

WP_TYPE_BEGIN(Separator, "Separator", Element)
    WP_PROP_THEME(ti, Separator, "color", color, ThemeToken::CardBorder, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
