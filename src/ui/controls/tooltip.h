// 悬停提示：鼠标停在带 tooltip 属性的元素上 600ms 后，在鼠标下方弹一个小黑框。
//
// 为什么要一个"全局单例"而不是每个元素一个 Tooltip 子元素：
// 每个元素挂一个的话，1000 行列表就是 1000 个隐藏元素参与 Measure（即使 visible=false
// 也仍在树里），而真正显示的永远只有一个。所以由 Root 拥有一个，按需显示。
//
// 和 ContextMenu / ComboBox 下拉共用 topLayer 通道（Element::topLayer）——
// 不为 Tooltip 另开一条浮层路径，否则"点空白处关闭所有浮层"要写第二遍。
#pragma once

#include "ui/element.h"

#include <string>

namespace wp {

class Tooltip : public Element {
public:
    // 显示在 (anchor) 下方 8px 处；超出窗口右/下边界时往内收。
    void ShowAt(Point anchor, const std::string& text);
    void Hide();
    bool IsShown() const { return shown_; }

    // 鼠标当前位置与"该显示哪个元素的 tooltip"。宿主每帧调用。
    // 返回 true 表示需要重绘（悬停目标的 tooltip 变了）。
    static bool UpdateHover(Element* root, Point mouse, u64 nowMs);

    void Render(Painter& p) override;
    // 浮层通道走的是 RenderTopLayer 而不是 Render —— 不写这个的话，
    // 元素进了 topLayer 也不会被画（实测：ShowAt、topLayer=1 都对，画面就是没有）。
    void RenderTopLayer(Painter& p) override { Render(p); }

    WP_OBJECT_BODY(Tooltip)

protected:
    Size MeasureOverride(Size available) override;

private:
    // 最大宽度：超出自动折行（WPF ToolTip 里放 TextBlock TextWrapping="Wrap" 的对应物）。
    // 单行提示不受影响（宽度不够才折）。
    f32 maxWidth = 360.0f;
    std::string text_;
    bool shown_ = false;
    f32 shownAtMs_ = 0.0f;

    // Tooltip 固定用深色小框（不跟主题的 CardBg）：
    // 浅色主题下 CardBg 和窗口背景几乎同色，实测弹出来完全看不见框。
    // 深色小框在任何主题下都有足够对比度，这也是 Windows/macOS/VS Code 的通用做法。
    Color background = Color{ 0.13f, 0.15f, 0.19f, 0.96f };
    Color foreground = Color{ 0.95f, 0.96f, 0.98f, 1.0f };
    Color borderColor = Color{ 0.0f, 0.0f, 0.0f, 0.0f };
};

// 取/建根元素上的唯一 Tooltip 实例
Tooltip* EnsureTooltip(Element* root);

}  // namespace wp
