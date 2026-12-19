#include "ui/controls/slider.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wp {

namespace {
constexpr f32 kCaptionRowHeight = 26.0f; // 上方标题/数值行，点这里不触发拖动
constexpr f32 kTrackOffset = 38.0f;
// 原来的 kTrackHeight / kKnobRadius 改成成员变量（trackThickness / thumbRadius），样式可覆盖。
constexpr f32 kCompactHeight = 30.0f;
constexpr f32 kCompactCaptionW = 34.0f; // 紧凑模式下左侧标题占宽
constexpr f32 kCompactValueW = 34.0f;   // 右侧数值占宽
// 竖向：标题占顶部 22，数值占底部 22，中间全是轨道
constexpr f32 kVerticalCaptionH = 22.0f;
constexpr f32 kVerticalValueH = 22.0f;
constexpr f32 kVerticalMinHeight = 120.0f;
constexpr f32 kVerticalMinWidth = 44.0f;
} // namespace

f32 Slider::ThumbR() const { return thumbRadius > 0.0f ? thumbRadius : 8.0f; }

Size Slider::MeasureOverride(Size available) {
    if (vertical) {
        // 竖向：宽度要够放圆钮（否则圆钮左右被裁），高度吃满父级
        const f32 w = std::max(kVerticalMinWidth, ThumbR() * 2.0f + 12.0f);
        const f32 h = available.h > 0.0f ? std::max(kVerticalMinHeight, available.h) : 180.0f;
        return Size{ w, h };
    }
    if (compact) {
        const f32 w = available.w > 0.0f ? available.w : 160.0f;
        return Size{ w, kCompactHeight };
    }
    return Size{ available.w > 0.0f ? available.w : 240.0f, 58.0f };
}

Rect Slider::TrackRect() const {
    if (vertical) {
        // 竖直线段：x 居中，上下各留标题/数值的位置
        const f32 cx = absBounds.x + absBounds.w * 0.5f;
        const f32 top = absBounds.y + kVerticalCaptionH;
        const f32 bottom = absBounds.y + absBounds.h - kVerticalValueH;
        const f32 h = std::max(20.0f, bottom - top);
        return Rect{ cx - trackThickness * 0.5f, top, trackThickness, h };
    }
    if (compact) {
        // 单行：[标题][轨道][数值]，轨道垂直居中
        const f32 x = absBounds.x + kCompactCaptionW;
        const f32 w = std::max(10.0f, absBounds.w - kCompactCaptionW - kCompactValueW);
        return Rect{ x, absBounds.y + (kCompactHeight - trackThickness) * 0.5f, w, trackThickness };
    }
    return Rect{ absBounds.x, absBounds.y + kTrackOffset, std::max(10.0f, absBounds.w), trackThickness };
}

void Slider::UpdateFromX(f32 x) {
    const Rect t = TrackRect();
    const f32 k = Clamp01((x - (t.x + ThumbR())) / std::max(1.0f, t.w - 2.0f * ThumbR()));
    f32 v = minimum + k * (maximum - minimum);
    if (step > 0.0001f) v = std::round(v / step) * step;

    const f32 lo = std::min(minimum, maximum);
    const f32 hi = std::max(minimum, maximum);
    const f32 next = std::clamp(v, lo, hi);
    if (next == value) return;

    value = next;
    // 走通知而不是直接 InvalidateVisual：既要重绘，也要让双向绑定把值写回 ViewModel
    OnPropertyChanged("value");
    if (onValueChanged) onValueChanged(value);
}

void Slider::UpdateFromY(f32 y) {
    const Rect t = TrackRect();
    // 轨道的有效段是 [top+R, bottom-R]；y 越大值越小（竖向滑条向上增长）
    const f32 bottomRef = t.y + t.h - ThumbR();
    const f32 k = Clamp01((bottomRef - y) / std::max(1.0f, t.h - 2.0f * ThumbR()));
    f32 v = minimum + k * (maximum - minimum);
    if (step > 0.0001f) v = std::round(v / step) * step;

    const f32 lo = std::min(minimum, maximum);
    const f32 hi = std::max(minimum, maximum);
    const f32 next = std::clamp(v, lo, hi);
    if (next == value) return;

    value = next;
    OnPropertyChanged("value");
    if (onValueChanged) onValueChanged(value);
}

bool Slider::OnMouseDown(Point p) {
    if (vertical) {
        // 竖向：点标题/数值区不触发拖动，只有轨道段可拖
        const Rect t = TrackRect();
        if (p.y < t.y - ThumbR() || p.y > t.y + t.h + ThumbR()) return false;
        dragging_ = true;
        UpdateFromY(p.y);
        return true;
    }
    if (!compact && p.y < absBounds.y + kCaptionRowHeight) return false;
    dragging_ = true;
    UpdateFromX(p.x);
    return true;
}

void Slider::OnMouseMove(Point p, bool) {
    if (!dragging_) return;
    if (vertical) UpdateFromY(p.y);
    else UpdateFromX(p.x);
}

void Slider::OnMouseUp(Point) { dragging_ = false; }

bool Slider::WantsHandCursor(Point) const { return true; }

void Slider::Render(Painter& p) {
    const Rect b = absBounds;

    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", static_cast<int>(decimals), static_cast<double>(value));
    std::string vs = buf;
    if (!unit.empty()) vs += " " + unit;

    if (vertical) {
        // 竖向：标题在顶部居中，数值在底部居中，轨道从下往上填充
        auto capV = ui::MakeText(caption, 12.0f, false, 0.0f);
        p.DrawText(*capV, Rect{ b.x, b.y, b.w, kVerticalCaptionH }, theme::Tok(ThemeToken::TextSecondary),
                   HAlign::Center, VAlign::Middle);
        auto valV = ui::MakeText(vs, 12.0f, true, 0.0f);
        p.DrawText(*valV, Rect{ b.x, b.y + b.h - kVerticalValueH, b.w, kVerticalValueH },
                   theme::Tok(ThemeToken::TextPrimary), HAlign::Center, VAlign::Middle);

        const Rect track = TrackRect();
        p.FillRoundRect(track, track.w * 0.5f, theme::Tok(ThemeToken::Track));

        const f32 span = (maximum - minimum);
        const f32 k = span > 0.0001f ? Clamp01((value - minimum) / span) : 0.0f;
        // 圆钮中心从轨道底部往上升
        const f32 bottomRef = track.y + track.h - ThumbR();
        const f32 knobY = bottomRef - k * (track.h - 2.0f * ThumbR());
        if (knobY < track.y + track.h - 1.0f) {
            p.FillRoundRect(Rect{ track.x, knobY, track.w, track.y + track.h - knobY }, track.w * 0.5f, fill);
        }
        const Point c{ track.x + track.w * 0.5f, knobY };
        p.FillCircle(c, ThumbR(), thumbColor);
        p.FillCircle(c, 4.0f, fill);
        return;
    }

    if (compact) {
        // 单行：标题 | 轨道 | 数值
        auto cap = ui::MakeText(caption, 12.0f, false, 0.0f);
        p.DrawText(*cap, Rect{ b.x, b.y, kCompactCaptionW - 4.0f, b.h }, theme::Tok(ThemeToken::TextSecondary),
                   HAlign::Left, VAlign::Middle);

        const Rect track = TrackRect();
        p.FillRoundRect(track, 3.0f, theme::Tok(ThemeToken::Track));

        const f32 span = (maximum - minimum);
        const f32 k = span > 0.0001f ? Clamp01((value - minimum) / span) : 0.0f;
        const f32 knobX = track.x + ThumbR() + k * (track.w - 2.0f * ThumbR());
        if (knobX > track.x + 1.0f) {
            p.FillRoundRect(Rect{ track.x, track.y, knobX - track.x, track.h }, 3.0f, fill);
        }
        const Point knobCenter{ knobX, track.y + track.h * 0.5f };
        p.FillCircle(knobCenter, ThumbR(), thumbColor);
        p.FillCircle(knobCenter, 4.0f, fill);

        auto val = ui::MakeText(vs, 12.0f, true, 0.0f);
        p.DrawText(*val, Rect{ b.x + b.w - kCompactValueW, b.y, kCompactValueW, b.h },
                   theme::Tok(ThemeToken::TextPrimary), HAlign::Right, VAlign::Middle);
        return;
    }

    auto cap = ui::MakeText(caption, 13.0f, false, 0.0f);
    p.DrawText(*cap, Rect{ b.x, b.y, b.w, 20.0f }, theme::Tok(ThemeToken::TextSecondary), HAlign::Left, VAlign::Middle);

    auto val = ui::MakeText(vs, 13.0f, true, 0.0f);
    p.DrawText(*val, Rect{ b.x, b.y, b.w, 20.0f }, theme::Tok(ThemeToken::TextPrimary), HAlign::Right, VAlign::Middle);

    const Rect track = TrackRect();
    p.FillRoundRect(track, 3.0f, theme::Tok(ThemeToken::Track));

    const f32 span = (maximum - minimum);
    const f32 k = span > 0.0001f ? Clamp01((value - minimum) / span) : 0.0f;
    const f32 knobX = track.x + ThumbR() + k * (track.w - 2.0f * ThumbR());
    if (knobX > track.x + 1.0f) {
        p.FillRoundRect(Rect{ track.x, track.y, knobX - track.x, track.h }, 3.0f, fill);
    }
    const Point knobCenter{ knobX, track.y + track.h * 0.5f };
    // 旋钮外圈取卡片底色（深色主题下是浅灰、浅色主题下是白），保证两种主题下都有轮廓
    p.FillCircle(knobCenter, ThumbR(), thumbColor);
    p.FillCircle(knobCenter, 4.0f, fill);
}

WP_TYPE_BEGIN(Slider, "Slider", Element)
    WP_PROP(ti, Slider, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Slider, "unit", unit, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, Slider, "minimum", minimum, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Slider, "maximum", maximum, wp::Value::From(100.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Slider, "step", step, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Slider, "value", value, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Slider, "trackThickness", trackThickness, wp::Value::From(6.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Slider, "thumbRadius", thumbRadius, wp::Value::From(8.0f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, Slider, "thumbColor", thumbColor, ThemeToken::CardBg, wp::Prop_AffectsRender);
    WP_PROP(ti, Slider, "compact", compact, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Slider, "vertical", vertical, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Slider, "decimals", decimals, wp::Value::From(i32{ 2 }), wp::Prop_AffectsRender);
    // 默认绑 SliderFill 而不是 fill：fill 在灰阶主题里是浅灰（WinForms 按钮），
    // 滑块需要能在灰轨道上跳出来的颜色。XML 里仍可显式写 fill="#..." 覆盖。
    WP_PROP_THEME(ti, Slider, "fill", fill, ThemeToken::SliderFill, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
