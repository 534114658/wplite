// 卡片分组：标题 + 内容（纵向排列）
//
// 两种标题形态：
//   captionInline=false（默认）：标题独立一行 + 下方分隔线，内容从分隔线往下排（表单风格）
//   captionInline=true：标题"压"在上边框线上（WPF GroupBox 默认观感），不为标题留整行高度
//
// 后者用于"同样内容要塞进更矮的空间"的场景——每组能省 26px（标题行 44 → 18）。
#pragma once
#include "ui/element.h"
#include <string>
namespace wp {
class GroupBox : public Element {
public:
    std::string caption;
    // 标题画在边框线上（WPF 默认观感）。默认 false 保持原有表单风格。
    bool captionInline = false;
    f32 padding = 16.0f;
    f32 spacing = 10.0f;
    Color background = theme::Tok(ThemeToken::CardBg);
    Color border = theme::Tok(ThemeToken::CardBorder);
    void Render(Painter& p) override;
    WP_OBJECT_BODY(GroupBox)
protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;
private:
    f32 ContentTop() const;  // 内容区顶部的绝对 y
    f32 HeaderSpace() const; // 内容区上方占用的高度（Measure 用）
};
} // namespace wp
