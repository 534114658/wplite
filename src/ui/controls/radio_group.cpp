#include "ui/controls/radio_group.h"

#include "core/base.h"
#include "theme/theme.h"
#include "ui/controls/item.h"
#include "ui/ui_util.h"

namespace wp {

namespace {
constexpr f32 kTabHeight = 28.0f;
constexpr f32 kTabGap = 8.0f;
constexpr f32 kCaptionHeight = 30.0f; // 标题行高，胶囊从这之下开始
} // namespace

Size RadioGroup::MeasureOverride(Size available) {
    return Size{ available.w > 0.0f ? available.w : 300.0f, 60.0f };
}

RadioGroup::~RadioGroup() {
    if (source_) source_->Unsubscribe(this);
}

void RadioGroup::SetItemsSource(ObservableList* src) {
    if (source_ == src) return;
    if (source_) source_->Unsubscribe(this);
    source_ = src;
    if (source_) source_->Subscribe(this);
    InvalidateMeasure();
    InvalidateVisual();
}

void RadioGroup::OnCollectionChanged() {
    const i32 n = static_cast<i32>(ItemTexts().size());
    if (selectedIndex >= n) selectedIndex = n > 0 ? n - 1 : 0;
    if (selectedIndex < 0) selectedIndex = 0;
    InvalidateMeasure();
    InvalidateVisual();
}

std::vector<std::string> RadioGroup::ItemTexts() const {
    if (source_) return source_->Items();
    std::vector<std::string> out;
    for (auto& c : ownedChildren) {
        if (auto* it = dynamic_cast<Item*>(c.get())) out.push_back(it->text);
    }
    return out;
}

std::vector<Rect> RadioGroup::Tabs() const {
    std::vector<Rect> out;
    f32 x = absBounds.x;
    const f32 y = absBounds.y + kCaptionHeight;
    for (const auto& s : ItemTexts()) {
        auto l = ui::MakeText(s, 13.0f, false, 0.0f);
        const f32 w = (l ? l->GetSize().w : 24.0f) + 26.0f;
        out.push_back(Rect{ x, y, w, kTabHeight });
        x += w + kTabGap;
    }
    return out;
}

bool RadioGroup::OnMouseDown(Point p) {
    const auto tabs = Tabs();
    for (size_t i = 0; i < tabs.size(); ++i) {
        if (tabs[i].Contains(p)) {
            if (selectedIndex != static_cast<i32>(i)) {
                selectedIndex = static_cast<i32>(i);
                OnPropertyChanged("selectedIndex"); // 重绘 + 双向绑定回写
            }
            return true;
        }
    }
    return false;
}

bool RadioGroup::WantsHandCursor(Point) const { return true; }

void RadioGroup::OnMouseMove(Point p, bool dragging) {
    if (dragging) return;
    // 悬停高亮：只影响绘制，不参与布局
    i32 hoveredIndex = -1;
    const auto tabs = Tabs();
    for (size_t i = 0; i < tabs.size(); ++i) {
        if (tabs[i].Contains(p)) {
            hoveredIndex = static_cast<i32>(i);
            break;
        }
    }
    if (hoveredIndex != hoverIndex_) {
        hoverIndex_ = hoveredIndex;
        InvalidateVisual();
    }
}

void RadioGroup::OnMouseLeave() {
    if (hoverIndex_ != -1) {
        hoverIndex_ = -1;
        InvalidateVisual();
    }
}

void RadioGroup::Render(Painter& p) {
    auto cap = ui::MakeText(caption, 13.0f, false, 0.0f);
    p.DrawText(*cap, Rect{ absBounds.x, absBounds.y, absBounds.w, 20.0f }, theme::Tok(ThemeToken::TextSecondary), HAlign::Left,
               VAlign::Middle);

    const auto parts = ItemTexts();
    const auto tabs = Tabs();
    for (size_t i = 0; i < tabs.size() && i < parts.size(); ++i) {
        const bool sel = (static_cast<i32>(i) == selectedIndex);
        const bool hover = (static_cast<i32>(i) == hoverIndex_) && !sel;
        // 底色优先级：选中 > 悬停 > 常态。悬停用 ChipHover（= WPF Aero2 的按钮 hover 浅蓝），
        // 未选中被悬停时底色才变化，选中项本身已是 checkedFill，不再叠加。
        const Color bg = sel     ? checkedFill
                         : hover ? theme::Tok(ThemeToken::ChipHover)
                                 : theme::Tok(ThemeToken::ChipBg);
        // 文字/描边随底色走：checkedFill 上用 AccentText，其余用 TextPrimary（两者都是"和底色反相"的）
        const Color fg = sel ? theme::Tok(ThemeToken::AccentText) : theme::Tok(ThemeToken::TextPrimary);
        p.FillRoundRect(tabs[i], 14.0f, bg);
        p.StrokeRoundRect(tabs[i], 14.0f, fg, 1.0f);
        auto tl = ui::MakeText(parts[i], 13.0f, sel, 0.0f);
        p.DrawText(*tl, tabs[i], fg, HAlign::Center, VAlign::Middle);
    }
}

WP_TYPE_BEGIN(RadioGroup, "RadioGroup", Element)
    WP_PROP(ti, RadioGroup, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, RadioGroup, "selectedIndex", selectedIndex, wp::Value::From(i32{ 0 }), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, RadioGroup, "checkedFill", checkedFill, ThemeToken::Accent, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
