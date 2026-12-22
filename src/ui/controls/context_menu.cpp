#include "ui/controls/context_menu.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

namespace {
constexpr f32 kTextPad = 26.0f;   // 左侧统一缩进（给 ✓ 留位）
constexpr f32 kMinWidth = 120.0f;
constexpr f32 kCorner = 8.0f;
} // namespace

f32 ContextMenu::RowTop(size_t index) const {
    f32 y = 0.0f;
    for (size_t i = 0; i < index && i < items.size(); ++i) {
        y += items[i].separator ? kSeparatorHeight : kItemHeight;
    }
    return y;
}

f32 ContextMenu::ComputeHeight() const {
    f32 h = 0.0f;
    for (const auto& it : items) h += it.separator ? kSeparatorHeight : kItemHeight;
    return h + 8.0f;   // 上下 4 的内边距
}

f32 ContextMenu::ComputeWidth() const {
    f32 w = kMinWidth;
    for (const auto& it : items) {
        if (it.separator) continue;
        auto l = ui::MakeText(it.text, 13.0f, false, 0.0f);
        if (l) w = std::max(w, l->GetSize().w + kTextPad + 14.0f);
    }
    return w;
}

void ContextMenu::Show(Element* root, Point at) {
    if (!root || items.empty()) return;
    if (open_) Close();

    ownerRoot_ = root;
    const f32 w = ComputeWidth();
    const f32 h = ComputeHeight();

    // 贴着鼠标右下展开；超出窗口则翻到左上
    const Rect win = root->absBounds;
    f32 x = at.x;
    f32 y = at.y;
    if (x + w > win.x + win.w) x = std::max(win.x, at.x - w);
    if (y + h > win.y + win.h) y = std::max(win.y, at.y - h);

    absBounds = Rect{ x, y, w, h };
    hover_ = -1;
    open_ = true;
    root->topLayer.push_back(this); // 直接进浮层，宿主负责分发点击与关闭
}

void ContextMenu::Close() {
    if (!open_) return;
    open_ = false;
    hover_ = -1;
    if (ownerRoot_) {
        auto& layer = ownerRoot_->topLayer;
        layer.erase(std::remove(layer.begin(), layer.end(), this), layer.end());
    }
    InvalidateVisual();
}

void ContextMenu::DismissTopLayer() { Close(); }

void ContextMenu::RenderTopLayer(Painter& p) {
    if (!open_) return;

    p.FillRoundRect(absBounds, kCorner, theme::Tok(ThemeToken::CardBg));
    p.StrokeRoundRect(absBounds, kCorner, theme::Tok(ThemeToken::CardBorder), 1.0f);

    for (size_t i = 0; i < items.size(); ++i) {
        const Item& it = items[i];
        const f32 y = absBounds.y + 4.0f + RowTop(i);
        if (it.separator) {
            const f32 ly = y + kSeparatorHeight * 0.5f;
            p.StrokeLine(Point{ absBounds.x + 8.0f, ly }, Point{ absBounds.Right() - 8.0f, ly },
                         theme::Tok(ThemeToken::CardBorder), 1.0f);
            continue;
        }
        const Rect row{ absBounds.x + 4.0f, y, absBounds.w - 8.0f, kItemHeight };
        const bool hot = it.enabled && static_cast<i32>(i) == hover_;
        if (hot) p.FillRoundRect(row, 5.0f, theme::Tok(ThemeToken::Accent));

        Color fg = hot ? theme::Tok(ThemeToken::AccentText) : theme::Tok(ThemeToken::TextPrimary);
        if (!it.enabled) fg = fg.WithAlpha(0.38f);

        // 勾选标记
        if (it.checked) {
            auto ck = ui::MakeText("\xE2\x9C\x93", 12.0f, false, 0.0f);   // ✓
            if (ck) p.DrawText(*ck, Rect{ row.x + 8.0f, row.y, 16.0f, row.h }, fg, HAlign::Left, VAlign::Middle);
        }
        auto l = ui::MakeText(it.text, 13.0f, false, 0.0f);
        if (l) p.DrawText(*l, Rect{ row.x + kTextPad, row.y, row.w - kTextPad, row.h }, fg, HAlign::Left,
                          VAlign::Middle);
    }
}

bool ContextMenu::HitTestTopLayer(Point p) const { return open_ && absBounds.Contains(p); }

i32 ContextMenu::IndexAt(Point p) const {
    if (!absBounds.Contains(p)) return -1;
    const f32 rel = p.y - absBounds.y - 4.0f;
    if (rel < 0.0f) return -1;
    // 逐项累加行高定位（分隔符占 kSeparatorHeight）
    f32 y = 0.0f;
    for (size_t i = 0; i < items.size(); ++i) {
        const f32 h = items[i].separator ? kSeparatorHeight : kItemHeight;
        if (rel >= y && rel < y + h) {
            if (items[i].separator) return -1;
            return static_cast<i32>(i);
        }
        y += h;
    }
    return -1;
}

void ContextMenu::OnMouseMove(Point p, bool) {
    const i32 idx = IndexAt(p);
    const i32 eff = (idx >= 0 && idx < static_cast<i32>(items.size()) && items[idx].enabled) ? idx : -1;
    if (eff != hover_) {
        hover_ = eff;
        InvalidateVisual();
    }
}

bool ContextMenu::OnMouseDown(Point p) {
    const i32 idx = IndexAt(p);
    // 点是分隔符 / 禁用项：菜单不关，也不回调
    if (idx < 0) return true;
    if (!items[static_cast<size_t>(idx)].enabled) return true;
    // 先关再回调：回调里可能又开新菜单
    Close();
    if (onSelect) {
        auto cb = onSelect;   // 回调里可能重建整个菜单对象
        cb(idx);
    }
    return true;
}

WP_TYPE_BEGIN(ContextMenu, "ContextMenu", Element)
WP_TYPE_END()

} // namespace wp
