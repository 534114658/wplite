#include "ui/containers/group_box.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

namespace {
// 默认（caption 独立一行）：标题 13px + 分隔线，内容从这条线往下排
constexpr f32 kHeaderHeight = 44.0f;
// inline 模式：标题"压"在上边框线上，只占边框内侧顶部的这一条高
constexpr f32 kInlineHeaderH = 18.0f;
} // namespace

// 内容区顶部（绝对坐标）。inline 时标题压在边框上，内容从边框内侧开始，
// 但至少要留出标题那一条的高度（否则 padding 小时文字会盖住标题）。
f32 GroupBox::ContentTop() const {
    return absBounds.y + (captionInline ? std::max(padding, kInlineHeaderH) : kHeaderHeight);
}

// 内容区上方占用（用于 Measure 累加）
f32 GroupBox::HeaderSpace() const {
    // inline：标题压在上边框（15px 文字，向上溢出 1px）→ 下方再留 2px 呼吸，避免和内容贴死
    return captionInline ? std::max(padding, kInlineHeaderH) + 2.0f : kHeaderHeight;
}

Size GroupBox::MeasureOverride(Size available) {
    const f32 innerW = available.w > 0.0f ? std::max(0.0f, available.w - padding * 2.0f) : 0.0f;
    f32 h = 0.0f;
    bool first = true;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const Size cs = c->Measure(Size{ innerW, 1.0e6f });
        if (!first) h += spacing;
        h += cs.h;
        first = false;
    }
    return Size{ available.w > 0.0f ? available.w : innerW + padding * 2.0f, HeaderSpace() + h + padding };
}

void GroupBox::ArrangeOverride(Size finalSize) {
    const f32 innerW = std::max(0.0f, finalSize.w - padding * 2.0f);
    f32 y = ContentTop();
    bool first = true;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        if (!first) y += spacing;
        const f32 h = c->desiredSize.h;
        c->Arrange(Rect{ absBounds.x + padding, y, c->width > 0.0f ? c->width : innerW, h });
        y += h;
        first = false;
    }
}

void GroupBox::Render(Painter& p) {
    p.FillRoundRect(absBounds, 12.0f, background);
    p.StrokeRoundRect(absBounds, 12.0f, border, 1.0f);

    if (!caption.empty()) {
        auto cap = ui::MakeText(caption, 13.0f, true, 0.0f);
        const f32 tw = cap ? cap->GetSize().w : 0.0f;
        if (captionInline) {
            // 标题"压"在上边框线上：先用背景色擦掉那一截边框（模拟"断开的边框"），再画文字。
            // 这是 WPF GroupBox 的默认观感，比起独立一行标题省 26px/组。
            const f32 tx = absBounds.x + padding; // 标题左边距与 A 组（非 inline）保持一致
            p.FillRect(Rect{ tx - 5.0f, absBounds.y - 1.0f, tw + 10.0f, 2.5f }, background);
            p.DrawText(*cap, Rect{ tx, absBounds.y - 1.0f, tw + 2.0f, 15.0f }, theme::Tok(ThemeToken::TextPrimary),
                       HAlign::Left, VAlign::Middle);
        } else {
            p.DrawText(*cap, Rect{ absBounds.x + padding, absBounds.y + 13.0f, absBounds.w - padding * 2.0f, 18.0f },
                       theme::Tok(ThemeToken::TextPrimary), HAlign::Left, VAlign::Middle);
            // 标题下方那条分隔线（inline 模式不需要，标题已经占着那条线）
            p.FillRect(Rect{ absBounds.x + padding, absBounds.y + 38.0f, absBounds.w - padding * 2.0f, 1.0f },
                       theme::Tok(ThemeToken::Divider));
        }
    }

    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
}

WP_TYPE_BEGIN(GroupBox, "GroupBox", Element)
    WP_PROP(ti, GroupBox, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    // captionInline：标题画在边框线上（WPF GroupBox 默认观感），不为标题留整行高度。
    // 默认 false 保持原有"标题独立一行 + 分隔线"的表单风格。
    WP_PROP(ti, GroupBox, "captionInline", captionInline, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP(ti, GroupBox, "padding", padding, wp::Value::From(16.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, GroupBox, "spacing", spacing, wp::Value::From(10.0f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, GroupBox, "background", background, ThemeToken::CardBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, GroupBox, "border", border, ThemeToken::CardBorder, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
