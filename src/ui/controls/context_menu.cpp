#include "ui/controls/context_menu.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

namespace {
constexpr f32 kTextPad = 14.0f;
constexpr f32 kMinWidth = 120.0f;
constexpr f32 kCorner = 8.0f;
} // namespace

f32 ContextMenu::ComputeWidth() const {
    f32 w = kMinWidth;
    for (const auto& s : items) {
        auto l = ui::MakeText(s, 13.0f, false, 0.0f);
        if (l) w = std::max(w, l->GetSize().w + kTextPad * 2.0f);
    }
    return w;
}

void ContextMenu::Show(Element* root, Point at) {
    if (!root || items.empty()) return;
    if (open_) Close();

    ownerRoot_ = root;
    const f32 w = ComputeWidth();
    const f32 h = static_cast<f32>(items.size()) * ItemHeight() + PaddingV() * 2.0f;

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

    const f32 pad = PaddingV();
    for (size_t i = 0; i < items.size(); ++i) {
        const Rect row{ absBounds.x + 4.0f, absBounds.y + pad + static_cast<f32>(i) * ItemHeight(),
                        absBounds.w - 8.0f, ItemHeight() };

        if (static_cast<i32>(i) == hover_) {
            p.FillRoundRect(row, 5.0f, theme::Tok(ThemeToken::Accent));
        }

        auto l = ui::MakeText(items[i], 13.0f, false, 0.0f);
        if (l) {
            const Color fg =
                (static_cast<i32>(i) == hover_) ? theme::Tok(ThemeToken::AccentText) : theme::Tok(ThemeToken::TextPrimary);
            p.DrawText(*l, Rect{ row.x + kTextPad - 4.0f, row.y, row.w, row.h }, fg, HAlign::Left, VAlign::Middle);
        }
    }
}

bool ContextMenu::HitTestTopLayer(Point p) const { return open_ && absBounds.Contains(p); }

i32 ContextMenu::IndexAt(Point p) const {
    if (!absBounds.Contains(p)) return -1;
    const f32 rel = p.y - absBounds.y - PaddingV();
    if (rel < 0.0f) return -1;
    const auto idx = static_cast<i32>(rel / ItemHeight());
    return (idx >= 0 && idx < static_cast<i32>(items.size())) ? idx : -1;
}

void ContextMenu::OnMouseMove(Point p, bool) {
    const i32 idx = IndexAt(p);
    if (idx != hover_) {
        hover_ = idx;
        InvalidateVisual();
    }
}

bool ContextMenu::OnMouseDown(Point p) {
    const i32 idx = IndexAt(p);
    // 先关再回调：回调里可能又开新菜单
    Close();
    if (idx >= 0 && onSelect) onSelect(idx);
    return true;
}

WP_TYPE_BEGIN(ContextMenu, "ContextMenu", Element)
WP_TYPE_END()

} // namespace wp
