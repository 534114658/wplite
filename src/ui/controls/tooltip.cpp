#include "ui/controls/tooltip.h"

#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

namespace {
constexpr f32 kDelayMs = 600.0f;   // 悬停多久才弹（Windows 默认 500，这里稍长一点避免扫过就闪）
constexpr f32 kPadX = 10.0f;
constexpr f32 kPadY = 6.0f;
constexpr f32 kOffsetY = 8.0f;     // 光标下方留的距离
f32 g_awaySinceMs = 0.0f;          // 鼠标离开上一次目标的时刻（0 = 一直在同一目标上）

// 找到鼠标下"最近的带 tooltip 的祖先"（子元素没写 tooltip 时继承父元素的）
Element* TooltipTarget(Element* root, Point p) {
    Element* hit = root ? root->HitTest(p) : nullptr;
    for (Element* e = hit; e; e = e->Parent()) {
        if (!e->tooltip.empty()) return e;
    }
    return nullptr;
}
}  // namespace

// TooltipBg/Text/Border 在 tokens.h 里可能还没定义 —— 用 CardBg 系列兜底更稳，
// 但深色小框对浅色面板的对比度最好，所以这里直接给"接近不透明黑"，
// 由 Element 的 WP_PROP_THEME 覆盖成主题令牌值。
Size Tooltip::MeasureOverride(Size available) {
    (void)available;
    auto t = ui::MakeText(text_, 12.0f, false, maxWidth);
    const f32 tw = t ? t->GetSize().w : 0.0f;
    const f32 th = t ? t->GetSize().h : 16.0f;
    return Size{ tw + kPadX * 2.0f, std::max(22.0f, th + kPadY * 2.0f) };
}

void Tooltip::ShowAt(Point anchor, const std::string& text) {
    if (text.empty()) { Hide(); return; }
    if (shown_ && text == text_) {
        // 同一个提示文字：只跟手移动，不重新 Measure
        const Size s = desiredSize;
        Rect r{ anchor.x + 12.0f, anchor.y + kOffsetY, s.w, s.h };
        Element* root = Root();
        if (root) {
            const Rect win = root->absBounds;
            if (r.Right() > win.Right() - 4.0f) r.x = std::max(win.x + 4.0f, anchor.x - r.w - 8.0f);
            if (r.Bottom() > win.Bottom() - 4.0f) r.y = std::max(win.y + 4.0f, anchor.y - r.h - kOffsetY);
        }
        if (r.x != absBounds.x || r.y != absBounds.y) {
            absBounds = r;
            InvalidateVisual();
        }
        return;
    }
    text_ = text;
    shown_ = true;
    visible = true;   // RenderTopLayers 会跳过 !visible 的元素（和主树同一套过滤）
    InvalidateMeasure();
    // 先量一次，ShowAt 才能算出位置（Measure 需要"不限宽"）
    const Size s = MeasureOverride(Size{ 1.0e5f, 22.0f });
    // ★ 回写 desiredSize：同文本跟随分支（上面 shown_ && text == text_）拿的是 desiredSize。
    //   不回写的话它是 0 —— 单行不翻转的提示看不出问题（x/y 没变不重赋值），
    //   一旦需要左翻（r.x != absBounds.x）就会把 absBounds 重置成 0 宽，提示整块消失。
    desiredSize = s;
    Rect r{ anchor.x + 12.0f, anchor.y + kOffsetY, s.w, s.h };
    if (Element* root = Root()) {
        const Rect win = root->absBounds;
        if (r.Right() > win.Right() - 4.0f) r.x = std::max(win.x + 4.0f, anchor.x - r.w - 8.0f);
        if (r.Bottom() > win.Bottom() - 4.0f) r.y = std::max(win.y + 4.0f, anchor.y - r.h - kOffsetY);
    }
    absBounds = r;
    PushTopLayer();
    InvalidateVisual();
}

void Tooltip::Hide() {
    if (!shown_) return;
    shown_ = false;
    visible = false;
    PopTopLayer();
    InvalidateVisual();
}

bool Tooltip::UpdateHover(Element* root, Point mouse, u64 nowMs) {
    if (!root) return false;
    Tooltip* tip = EnsureTooltip(root);
    if (!tip) return false;

    static Element* s_lastTarget = nullptr;
    static u64 s_since = 0;

    Element* target = TooltipTarget(root, mouse);
    if (target != s_lastTarget) {
        s_lastTarget = target;
        s_since = nowMs;
        if (tip->IsShown()) {
            tip->Hide();
            return true;
        }
        return false;
    }
    if (!target) return false;

    // 已经在显示：跟手移动
    if (tip->IsShown()) {
        tip->ShowAt(mouse, target->tooltip);
        return true;
    }
    // 悬停够久才弹
    if (nowMs - s_since >= static_cast<u64>(kDelayMs)) {
        tip->ShowAt(mouse, target->tooltip);
        return true;
    }
    return false;
}

void Tooltip::Render(Painter& p) {
    if (!shown_ || text_.empty()) return;
    const Rect b = absBounds;
    p.FillRoundRect(b, 4.0f, background);
    if (borderColor.a > 0.01f) p.StrokeRoundRect(b, 4.0f, borderColor, 1.0f);
    const f32 tw = std::max(10.0f, b.w - kPadX * 2.0f);
    if (auto t = ui::MakeText(text_, 12.0f, false, tw)) {
        if (t->LineCount() > 1) {
            // 多行提示：从顶部排（垂直居中会让首行贴着上边框）
            p.DrawText(*t, Rect{ b.x + kPadX, b.y + kPadY, tw, std::max(10.0f, b.h - kPadY * 2.0f) }, foreground,
                       HAlign::Left, VAlign::Top);
        } else {
            p.DrawText(*t, Rect{ b.x + kPadX, b.y, tw, b.h }, foreground, HAlign::Left, VAlign::Middle);
        }
    }
}

Tooltip* EnsureTooltip(Element* root) {
    if (!root) return nullptr;
    static Tooltip* s_tip = nullptr;
    if (s_tip && s_tip->Parent() == root) return s_tip;
    // 放进 accessory 而不是 ownedChildren：Tooltip 是浮层，绝不能参与布局
    // （Once it enters ownedChildren, Window becomes a 2-child layout and the real
    //  content gets squeezed out —— 实测整窗白屏）
    auto owned = std::make_unique<Tooltip>();
    s_tip = owned.get();
    s_tip->visible = false;
    s_tip->parent = root;
    root->accessory = std::move(owned);
    return s_tip;
}

WP_TYPE_BEGIN(Tooltip, "Tooltip", Element)
    WP_PROP(ti, Tooltip, "text", text_, wp::Value::From(std::string()), wp::Prop_None);
    // 不用 WP_PROP_THEME：tooltip 的颜色刻意不跟主题（理由见 tooltip.h）
    WP_PROP(ti, Tooltip, "background", background, wp::Value::From(Color{}), wp::Prop_AffectsRender);
    WP_PROP(ti, Tooltip, "foreground", foreground, wp::Value::From(Color{}), wp::Prop_AffectsRender);
    WP_PROP(ti, Tooltip, "borderColor", borderColor, wp::Value::From(Color{}), wp::Prop_AffectsRender);
WP_TYPE_END()

}  // namespace wp
