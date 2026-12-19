#include "ui/controls/combo_box.h"

#include "theme/theme.h"
#include "ui/controls/item.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <chrono>

namespace {
long long ComboNowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
} // namespace

namespace wp {

namespace {
constexpr f32 kItemHeight = 34.0f;
constexpr f32 kListPadding = 6.0f;
constexpr f32 kListGap = 6.0f; // 列表与 chip 的间距
} // namespace

Size ComboBox::MeasureOverride(Size available) {
    return Size{ available.w > 0.0f ? available.w : 260.0f, 40.0f };
}

ComboBox::~ComboBox() {
    if (source_) source_->Unsubscribe(this);
}

void ComboBox::SetItemsSource(ObservableList* src) {
    if (source_ == src) return;
    if (source_) source_->Unsubscribe(this);
    source_ = src;
    if (source_) source_->Subscribe(this);
    InvalidateMeasure();
    InvalidateVisual();
}

void ComboBox::OnCollectionChanged() {
    // 集合变短时选中项可能越界：夹回有效范围，否则 ItemRect 会算出框外矩形
    const i32 n = static_cast<i32>(ItemTexts().size());
    if (selectedIndex >= n) selectedIndex = n > 0 ? n - 1 : 0;
    if (selectedIndex < 0) selectedIndex = 0;
    InvalidateMeasure();
    InvalidateVisual();
}

std::vector<std::string> ComboBox::ItemTexts() const { 
    if (source_) return source_->Items();
    std::vector<std::string> out;
    for (auto& c : ownedChildren) {
        if (auto* it = dynamic_cast<Item*>(c.get())) out.push_back(it->text);
    }
    return out;
}

Rect ComboBox::ChipRect() const {
    const auto parts = ItemTexts();
    std::string cur;
    if (selectedIndex >= 0 && selectedIndex < static_cast<i32>(parts.size())) cur = parts[static_cast<size_t>(selectedIndex)];

    auto curL = ui::MakeText(cur, 13.0f, false, 0.0f);
    const f32 cw = std::max(120.0f, (curL ? curL->GetSize().w : 0.0f) + 40.0f);
    return Rect{ absBounds.Right() - cw, absBounds.y + 4.0f, cw, absBounds.h - 8.0f };
}

Rect ComboBox::ListRect() const {
    const Rect chip = ChipRect();
    const auto parts = ItemTexts();

    const f32 w = std::max(chip.w, 150.0f);
    const f32 h = static_cast<f32>(parts.size()) * kItemHeight + kListPadding * 2.0f;

    const Rect rootRect = Root()->absBounds;
    f32 x = chip.Right() - w;
    f32 y = chip.Bottom() + kListGap;

    if (y + h > rootRect.Bottom() - kListGap) {
        y = chip.y - kListGap - h; // 下方放不下 → 向上弹
        if (y < rootRect.y + kListGap) y = rootRect.y + kListGap;
    }
    if (x < rootRect.x + kListGap) x = rootRect.x + kListGap;
    return Rect{ x, y, w, h };
}

Rect ComboBox::ItemRect(i32 index) const {
    const Rect list = ListRect();
    return Rect{ list.x + kListPadding, list.y + kListPadding + static_cast<f32>(index) * kItemHeight,
                 list.w - kListPadding * 2.0f, kItemHeight };
}

bool ComboBox::OnMouseDown(Point p) {
    const auto parts = ItemTexts();
    if (parts.empty()) return false;

    if (expanded_) {
        for (size_t i = 0; i < parts.size(); ++i) {
            if (ItemRect(static_cast<i32>(i)).Contains(p)) {
                const i32 picked = static_cast<i32>(i);
                DismissTopLayer();
                if (selectedIndex != picked) {
                    selectedIndex = picked;
                    OnPropertyChanged("selectedIndex");
                }
                return true;
            }
        }
        DismissTopLayer(); // 点 chip 或列表外 → 收起
        InvalidateVisual();
        return true;
    }

    // 刚被"点外部"关闭（同一次点击继续派发到自己）→ 不再重开，否则下拉"闪一下又开"
    if (dismissedAtMs_ != 0 && ComboNowMs() - dismissedAtMs_ < 150) return true;
    expanded_ = true;
    hoverIndex_ = -1;
    PushTopLayer();
    InvalidateVisual();
    return true;
}

void ComboBox::OnMouseMove(Point p, bool) {
    if (!expanded_) return;
    const auto parts = ItemTexts();
    i32 idx = -1;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (ItemRect(static_cast<i32>(i)).Contains(p)) idx = static_cast<i32>(i);
    }
    if (idx != hoverIndex_) {
        hoverIndex_ = idx;
        InvalidateVisual();
    }
}

bool ComboBox::WantsHandCursor(Point) const { return true; }

bool ComboBox::HitTestTopLayer(Point p) const {
    if (!expanded_) return false;
    return ChipRect().Contains(p) || ListRect().Contains(p);
}

void ComboBox::DismissTopLayer() {
    if (!expanded_) return;
    expanded_ = false;
    dismissedAtMs_ = ComboNowMs();
    hoverIndex_ = -1;
    PopTopLayer();
    InvalidateVisual();
}

void ComboBox::Render(Painter& p) {
    auto cap = ui::MakeText(caption, 13.0f, false, 0.0f);
    p.DrawText(*cap, Rect{ absBounds.x, absBounds.y, absBounds.w, absBounds.h }, theme::Tok(ThemeToken::TextSecondary), HAlign::Left,
               VAlign::Middle);

    const auto parts = ItemTexts();
    std::string cur;
    if (selectedIndex >= 0 && selectedIndex < static_cast<i32>(parts.size())) cur = parts[static_cast<size_t>(selectedIndex)];

    const Rect chip = ChipRect();
    auto curL = ui::MakeText(cur, 13.0f, false, 0.0f);

    p.FillRoundRect(chip, 6.0f, expanded_ ? theme::Tok(ThemeToken::ChipHover) : theme::Tok(ThemeToken::ChipBg));
    if (expanded_) p.StrokeRoundRect(chip, 6.0f, highlight, 1.0f);
    p.DrawText(*curL, Rect{ chip.x + 12.0f, chip.y, chip.w - 32.0f, chip.h }, theme::Tok(ThemeToken::TextPrimary), HAlign::Left,
               VAlign::Middle);

    // 下拉箭头（展开时朝上）
    const f32 ax = chip.Right() - 20.0f;
    const f32 ay = chip.y + chip.h * 0.5f;
    const Color arrowColor = expanded_ ? theme::Tok(ThemeToken::TextPrimary) : theme::Tok(ThemeToken::TextSecondary);
    if (expanded_) {
        p.StrokeLine(Point{ ax, ay + 2.0f }, Point{ ax + 4.0f, ay - 2.5f }, arrowColor, 1.4f);
        p.StrokeLine(Point{ ax + 4.0f, ay - 2.5f }, Point{ ax + 8.0f, ay + 2.0f }, arrowColor, 1.4f);
    } else {
        p.StrokeLine(Point{ ax, ay - 2.5f }, Point{ ax + 4.0f, ay + 2.0f }, arrowColor, 1.4f);
        p.StrokeLine(Point{ ax + 4.0f, ay + 2.0f }, Point{ ax + 8.0f, ay - 2.5f }, arrowColor, 1.4f);
    }
}

void ComboBox::RenderTopLayer(Painter& p) {
    if (!expanded_) return;
    const auto parts = ItemTexts();
    if (parts.empty()) return;

    const Rect list = ListRect();

    // 投影（无真实模糊，用一层半透明黑模拟层次）
    p.FillRoundRect(Rect{ list.x + 1.0f, list.y + 5.0f, list.w, list.h }, 9.0f, Color{ 0.0f, 0.0f, 0.0f, 0.45f });
    p.FillRoundRect(list, 9.0f, theme::Tok(ThemeToken::PopoverBg));
    p.StrokeRoundRect(list, 9.0f, theme::Tok(ThemeToken::CardBorder), 1.0f);

    for (size_t i = 0; i < parts.size(); ++i) {
        const Rect r = ItemRect(static_cast<i32>(i));
        const bool sel = (static_cast<i32>(i) == selectedIndex);
        const bool hov = (static_cast<i32>(i) == hoverIndex_);

        if (sel) p.FillRoundRect(r, 6.0f, highlight.WithAlpha(0.20f));
        else if (hov) p.FillRoundRect(r, 6.0f, theme::Tok(ThemeToken::ChipHover));

        auto t = ui::MakeText(parts[i], 13.0f, sel, 0.0f);
        p.DrawText(*t, Rect{ r.x + 12.0f, r.y, r.w - 34.0f, r.h }, sel ? theme::Tok(ThemeToken::Accent) : theme::Tok(ThemeToken::TextPrimary),
                   HAlign::Left, VAlign::Middle);

        if (sel) {
            const f32 cx = r.Right() - 22.0f;
            const f32 cy = r.y + r.h * 0.5f;
            p.StrokeLine(Point{ cx - 4.0f, cy }, Point{ cx - 1.0f, cy + 3.0f }, highlight, 1.8f);
            p.StrokeLine(Point{ cx - 1.0f, cy + 3.0f }, Point{ cx + 4.0f, cy - 3.5f }, highlight, 1.8f);
        }
    }
}

WP_TYPE_BEGIN(ComboBox, "ComboBox", Element)
    WP_PROP(ti, ComboBox, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, ComboBox, "selectedIndex", selectedIndex, wp::Value::From(i32{ 0 }), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ComboBox, "highlight", highlight, ThemeToken::Accent, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
