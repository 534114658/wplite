#include "ui/controls/check_box.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

namespace {
constexpr f32 kBoxSize = 18.0f;
} // namespace

Size CheckBox::MeasureOverride(Size available) {
    return Size{ available.w > 0.0f ? available.w : 200.0f, 40.0f };
}

bool CheckBox::OnMouseDown(Point) {
    checked = !checked;
    OnPropertyChanged("checked"); // 重绘 + 双向绑定回写
    return true;
}

bool CheckBox::WantsHandCursor(Point) const { return true; }

void CheckBox::Render(Painter& p) {
    const Rect box{ absBounds.x, absBounds.y + (absBounds.h - kBoxSize) * 0.5f, kBoxSize, kBoxSize };

    if (checked) {
        p.FillRoundRect(box, 4.0f, checkedFill);
        const Color tick{ theme::Tok(ThemeToken::AccentText) };
        p.StrokeLine(Point{ box.x + 4.2f, box.y + 9.4f }, Point{ box.x + 7.6f, box.y + 12.8f }, tick, 2.0f);
        p.StrokeLine(Point{ box.x + 7.6f, box.y + 12.8f }, Point{ box.x + 13.6f, box.y + 5.4f }, tick, 2.0f);
    } else {
        p.FillRoundRect(box, 4.0f, theme::Tok(ThemeToken::ChipBg));
        p.StrokeRoundRect(box, 4.0f, theme::Tok(ThemeToken::CardBorder), 1.0f);
    }

    auto l = ui::MakeText(caption, 13.5f, false, 0.0f);
    p.DrawText(*l, Rect{ box.Right() + 10.0f, absBounds.y, std::max(10.0f, absBounds.w - kBoxSize - 10.0f), absBounds.h },
               theme::Tok(ThemeToken::TextPrimary), HAlign::Left, VAlign::Middle);
}

WP_TYPE_BEGIN(CheckBox, "CheckBox", Element)
    WP_PROP(ti, CheckBox, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, CheckBox, "checked", checked, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, CheckBox, "checkedFill", checkedFill, ThemeToken::Accent, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
