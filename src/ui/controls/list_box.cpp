#include "ui/controls/list_box.h"

#include "theme/theme.h"
#include "ui/controls/item.h"
#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

namespace {
constexpr f32 kBarWidth = 3.0f; // 选中项旁边的强调条（竖向时在左，横向时在下）
} // namespace

ListBox::~ListBox() {
    if (source_) source_->Unsubscribe(this);
}

void ListBox::SetItemsSource(ObservableList* src) {
    if (source_ == src) return;
    if (source_) source_->Unsubscribe(this);
    source_ = src;
    if (source_) source_->Subscribe(this);
    InvalidateMeasure();
    InvalidateVisual();
}

void ListBox::OnCollectionChanged() {
    InvalidateItemCache();
    // 集合变短时选中项可能越界 —— 夹回有效范围，否则 ItemRect 会算出框外的矩形
    const i32 n = ItemCount();
    if (selectedIndex >= n) selectedIndex = n > 0 ? n - 1 : 0;
    if (selectedIndex < 0) selectedIndex = 0;
    InvalidateMeasure();
    InvalidateVisual();
}

// XML 子元素模式下的缓存：一次遍历把文本和图标都算好。
// 数据源模式根本不用缓存（直接引用 ObservableList 的 items_）。
void ListBox::EnsureItemCache() const {
    if (itemCacheValid_) return;
    itemCacheValid_ = true;
    textsCache_.clear();
    iconsCache_.clear();
    bool anyIcon = false;
    for (auto& c : ownedChildren) {
        if (auto* it = dynamic_cast<Item*>(c.get())) {
            textsCache_.push_back(it->text);
            iconsCache_.push_back(it->icon);
            if (!it->icon.empty()) anyIcon = true;
        }
    }
    // 一个图标都没有 = 不画图标，别留一堆空串占位
    if (!anyIcon) iconsCache_.clear();
}

const std::vector<std::string>& ListBox::ItemTexts() const {
    if (source_) return source_->Items();
    EnsureItemCache();
    return textsCache_;
}


const std::vector<std::string>& ListBox::ItemIcons() const {
    if (source_) return source_->Icons();
    EnsureItemCache();
    return iconsCache_;
}

i32 ListBox::ItemCount() const { return static_cast<i32>(ItemTexts().size()); }

Size ListBox::MeasureOverride(Size available) {
    const i32 n = std::max(0, ItemCount());
    if (IsHorizontal()) {
        // 横向：高度 = 单行项高，宽度铺满（每项等分）
        return Size{ available.w > 0.0f ? available.w : 360.0f, padding * 2.0f + itemHeight };
    }
    const f32 h = padding * 2.0f + static_cast<f32>(n) * itemHeight +
                  static_cast<f32>(std::max(0, n - 1)) * spacing;
    return Size{ available.w > 0.0f ? available.w : 200.0f, h };
}

Rect ListBox::ItemRect(i32 index) const {
    const i32 n = std::max(1, ItemCount());

    if (IsHorizontal()) {
        // 横向等分：扣掉 padding 和项间 spacing，剩下平均分
        const f32 inner = std::max(0.0f, absBounds.w - padding * 2.0f - spacing * static_cast<f32>(n - 1));
        const f32 itemW = inner / static_cast<f32>(n);
        return Rect{ absBounds.x + padding + static_cast<f32>(index) * (itemW + spacing),
                     absBounds.y + padding, itemW, itemHeight };
    }

    return Rect{ absBounds.x + padding, absBounds.y + padding + static_cast<f32>(index) * (itemHeight + spacing),
                 std::max(0.0f, absBounds.w - padding * 2.0f), itemHeight };
}

bool ListBox::OnMouseDown(Point p) {
    const i32 n = ItemCount();
    for (i32 i = 0; i < n; ++i) {
        if (ItemRect(i).Contains(p)) {
            if (selectedIndex != i) {
                selectedIndex = i;
                OnPropertyChanged("selectedIndex"); // 重绘 + 双向绑定回写
                if (onSelectionChanged) onSelectionChanged(i);
            }
            return true;
        }
    }
    return false;
}

void ListBox::OnMouseMove(Point p, bool) {
    const i32 n = ItemCount();
    i32 hit = -1;
    for (i32 i = 0; i < n; ++i) {
        if (ItemRect(i).Contains(p)) {
            hit = i;
            break;
        }
    }
    if (hit != hoverIndex_) {
        hoverIndex_ = hit;
        InvalidateVisual();
    }
}

bool ListBox::WantsHandCursor(Point) const { return true; }

void ListBox::Render(Painter& p) {
    const auto& parts = ItemTexts();
    const auto& icons = ItemIcons();
    const bool hasIcon = !icons.empty();
    const bool horizontal = IsHorizontal();

    // 可视区计算：只画屏幕里的那几十行。
    // 1000 行时这是"每帧 1000 次 MakeText"和"每帧 15 次 MakeText"的差别，
    // 而 MakeText = 建一个 DirectWrite 排版对象，是本框架最贵的单步操作。
    //
    // 可视矩形由 ScrollViewer 在 PushClip 之后填进 visibleRect（见 scroll_viewer.cpp）。
    // 没有滚动容器包着时 HasVisibleRect() 为 false，退化成全画 —— 短列表本来就该全画。
    i32 first = 0;
    i32 last = static_cast<i32>(parts.size()) - 1;
    if (!horizontal && HasVisibleRect() && !parts.empty()) {
        const f32 rowH = itemHeight + spacing;
        if (rowH > 0.5f) {
            const f32 contentTop = absBounds.y + padding;
            // 上下各多画一行做缓冲，快速滚动时边缘不会闪白
            first = std::max(0, static_cast<i32>((visibleRect.y - contentTop) / rowH) - 1);
            last = std::min(static_cast<i32>(parts.size()) - 1,
                            static_cast<i32>((visibleRect.Bottom() - contentTop) / rowH) + 1);
        }
        // 诊断：只在"这次画的条数"变化时打一行，避免每帧刷屏
        static i32 s_lastDrawn = -1;
        const i32 drawn = last - first + 1;
        if (drawn != s_lastDrawn) {
            s_lastDrawn = drawn;
            LogInfo("[perf] ListBox 绘制 %d 行 / 共 %d 行（可视区高 %.0fpx）", drawn,
                    static_cast<int>(parts.size()), visibleRect.h);
        }
    }

    for (i32 idx = first; idx <= last; ++idx) {
        const size_t i = static_cast<size_t>(idx);
        const Rect r = ItemRect(idx);
        const bool selected = (idx == selectedIndex);
        const bool hovered = (idx == hoverIndex_);

        if (selected) {
            p.FillRoundRect(r, 7.0f, theme::Tok(ThemeToken::SelectedBg));   // 选中底：同 Button，不能用 Accent
            if (horizontal) {
                // 横向 tab：强调条压在底部
                p.FillRoundRect(Rect{ r.x + r.w * 0.28f, r.y + r.h - kBarWidth, r.w * 0.44f, kBarWidth },
                                kBarWidth * 0.5f, accentText);
            } else {
                p.FillRoundRect(Rect{ r.x + 3.0f, r.y + r.h * 0.28f, kBarWidth, r.h * 0.44f }, kBarWidth * 0.5f,
                                accentText);
            }
        } else if (hovered) {
            p.FillRoundRect(r, 7.0f, hoverBackground);
        }

        const Color fg = selected ? accentText : foreground;
        const HAlign align = horizontal ? HAlign::Center : HAlign::Left;
        f32 textX = horizontal ? r.x + 6.0f : r.x + 14.0f;
        f32 textW = horizontal ? std::max(10.0f, r.w - 12.0f) : std::max(10.0f, r.x + r.w - textX - 6.0f);

        // 图标只在竖向布局画（横向 tab 用序号文字，挤在一起放图标反而乱）
        if (!horizontal && hasIcon && i < icons.size() && !icons[i].empty()) {
            const f32 iconSize = 24.0f;   // = 图标设计网格，1:1 渲染
            const Rect iconBox{ r.x + 12.0f, r.y + (r.h - iconSize) * 0.5f, iconSize, iconSize };
            p.StrokeSvgPath(icons[i], iconBox, fg, 1.4f, 24.0f);
            textX = iconBox.x + iconSize + 10.0f;
            textW = std::max(10.0f, r.x + r.w - textX - 6.0f);
        }

        auto l = ui::MakeText(parts[i], fontSize, selected, 0.0f);
        p.DrawText(*l, Rect{ textX, r.y, textW, r.h }, fg, align, VAlign::Middle);
    }
}

WP_TYPE_BEGIN(ListBox, "ListBox", Element)
    WP_PROP(ti, ListBox, "selectedIndex", selectedIndex, wp::Value::From(i32{ 0 }), wp::Prop_AffectsRender);
    WP_PROP(ti, ListBox, "orientation", orientation, wp::Value::From(std::string("vertical")),
            wp::Prop_AffectsMeasure | wp::Prop_AffectsRender);
    WP_PROP(ti, ListBox, "itemHeight", itemHeight, wp::Value::From(36.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, ListBox, "padding", padding, wp::Value::From(6.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, ListBox, "spacing", spacing, wp::Value::From(2.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, ListBox, "fontSize", fontSize, wp::Value::From(13.5f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, ListBox, "accentText", accentText, ThemeToken::AccentText, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ListBox, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ListBox, "hoverBackground", hoverBackground, ThemeToken::ChipHover, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
