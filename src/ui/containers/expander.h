// 折叠面板（WPF Expander 对应物）：头部（箭头 + 标题）+ 可折叠内容。
// 点击头部切换 expanded；expanded 是普通属性，可 TwoWay 绑定。
// 内容 = 所有子元素（按竖向堆叠，语义同 VStack，indent 缩进由本控件给）。
#pragma once
#include "ui/element.h"
#include <functional>
#include <string>
namespace wp {
class Expander : public Element {
public:
    std::string caption;
    bool expanded = false;
    f32 headerHeight = 28.0f;
    f32 indent = 0.0f;       // 内容区左缩进
    f32 spacing = 0.0f;      // 子元素竖向间距
    f32 fontSize = 13.5f;
    f32 arrowColorAlpha = 1.0f;
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    Color hoverBackground = theme::Tok(ThemeToken::ChipBg);
    // 展开/收起后回调（代码侧联动用；纯绑定场景不需要）
    std::function<void(bool)> onToggle;
    void Toggle();
    void SetExpanded(bool v, bool notify = true);
    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseLeave() override;
    void OnMouseUp(Point p) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(Expander)
protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;
private:
    bool HoverHeader(Point p) const;
    bool pressed_ = false;
    bool hovered_ = false;
};
} // namespace wp
