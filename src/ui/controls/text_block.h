// 文本块：支持自动换行、对齐、字号/粗体，内部缓存 IDWriteTextLayout
#pragma once

#include "ui/element.h"

#include <string>

namespace wp {

class TextBlock : public Element {
public:
    std::string text;
    f32 fontSize = 14.0f;
    bool bold = false;
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    std::string align = "left";  // left / center / right
    // top / center / bottom。默认 top：TextBlock 高度由文本决定，正常情况三者无差别；
    // 只有被父布局拉高时（HStack 默认 stretchHeight）才需要 center 跟旁边的按钮/输入框对齐。
    std::string valign = "top";
    // 折行 / 截断（WPF TextWrapping / TextTrimming 的对应物，2026-12-14 补）。
    //   textWrapping: "wrap"（默认）| "nowrap" —— nowrap 不折行，超宽按父容器裁剪
    //   textTrimming: "none"（默认）| "ellipsis" —— ellipsis 单行 + 末尾 …（列宽不足时提示被截断）
    // 注意默认值差异：WPF 的 TextWrapping 默认 NoWrap，这里默认 wrap 是为了不改变
    // 既有界面的多行排版（19 个 demo 依赖自动折行）；需要"一行到底"时显式写 nowrap。
    std::string textWrapping = "wrap";
    std::string textTrimming = "none";

    void Render(Painter& p) override;
    WP_OBJECT_BODY(TextBlock)

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;

private:
    void EnsureLayout(f32 maxWidth);

    std::shared_ptr<TextLayout> layout_;
    std::string cachedText_;
    f32 cachedSize_ = -1.0f;
    bool cachedBold_ = false;
    f32 cachedWidth_ = -2.0f;
    std::string cachedWrapping_;
    std::string cachedTrimming_;
    f32 measuredWidth_ = -1.0f; // Measure 阶段实际用的宽度（Arrange 拿它比对）
};

} // namespace wp
