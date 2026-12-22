// 切换按钮（WPF ToggleButton / 可选芯片）：点击切换 checked，TwoWay 绑定可用。
#pragma once
#include "ui/element.h"
#include <functional>
#include <string>
namespace wp {
class ToggleButton : public Element {
public:
    std::string text;
    bool checked = false;
    bool enabled = true;
    f32 fontSize = 13.0f;
    Color background = theme::Tok(ThemeToken::ChipBg);
    Color checkedBackground = theme::Tok(ThemeToken::SelectedBg);
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    Color checkedForeground = theme::Tok(ThemeToken::AccentText);
    std::function<void(bool)> onToggled;
    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseLeave() override;
    void OnMouseUp(Point p) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(ToggleButton)
protected:
    Size MeasureOverride(Size available) override;
private:
    void SetChecked(bool v, bool notify);
    bool pressed_ = false;
    bool hovered_ = false;
};
} // namespace wp
