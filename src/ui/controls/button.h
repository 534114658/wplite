// 按钮：渲染 + 点击回调。
// 回调用 std::function 而不是属性系统（lambda 不进 Value），
// 由应用层按 id 找到按钮后注入：
//   if (auto* b = FindById<Button>(root, "btnOpen")) b->clickHandler = [&]{ ... };
//
// 也用作工具栏的图标按钮：icon 非空时画 SVG path（源自 C# 的 StreamGeometry 字符串），
// selected 表示"当前选中的工具"（互斥选中态，等同于 RadioButton）。
#pragma once

#include "ui/element.h"

#include <functional>
#include <string>

namespace wp {

class Button : public Element {
public:
    std::string text;
    Color background = theme::Tok(ThemeToken::Accent);
    Color foreground = theme::Tok(ThemeToken::AccentText);
    Color hoverColor = theme::Tok(ThemeToken::Accent);

    // 图标（SVG path，见 core/svg_path.h）；非空时优先于 text 绘制
    std::string icon;
    Color iconColor = theme::Tok(ThemeToken::TextPrimary);
    bool selected = false; // 工具按钮的选中态（互斥）
    bool ghost = false;    // 无底色按钮（工具栏用）
    // 禁用态：不响应鼠标、不显示手型、整体淡化。直接在 handler 里用 busy 标志拦截时
    // 按钮外观不变，用户看不出"现在不能点"，所以要这个属性。
    bool enabled = true;

    std::function<void()> clickHandler;

    // 命令绑定：XML 里写 command="Apply"，点击时调 DataContext 上注册的同名命令。
    // 和 clickHandler 并存：clickHandler 优先（代码里显式设的更具体），
    // 都没有时才什么都不做。保留两条路是因为早期宿主全用 clickHandler，
    // 强行统一会让所有已有 demo 一起改。
    std::string command;

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseLeave() override;
    void OnMouseUp(Point p) override;
    // 执行绑定的命令（找不到 DataContext 或命令时记日志，不崩）
    void InvokeCommand();
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(Button)

protected:
    Size MeasureOverride(Size available) override;

private:
    bool pressed_ = false;
    bool hovered_ = false;
};

} // namespace wp
