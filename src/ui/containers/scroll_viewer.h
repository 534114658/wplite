// 可滚动容器：纵向排列若干子元素，超出视口时滚轮/滚动条滚动。
//
// 高度来源（按优先级）：
//   1. 显式 height 属性（XML 里写死，如 <ScrollViewer height="520">）
//   2. 父给的上界（available.h 是有限值时）
//   3. 内容高度（父没给上界时退回内容高度，等于不滚）
#pragma once

#include "ui/element.h"

namespace wp {

class ScrollViewer : public Element {
public:
    f32 padding = 0.0f;
    bool showScrollbar = true;
    // 用文字次要色的中透明版：浅色卡片上也能看见（Track/ChipHover 对白底几乎隐形）
    Color thumbColor = theme::Tok(ThemeToken::TextMuted);
    Color trackColor = theme::Tok(ThemeToken::Track);

    void Render(Painter& p) override;
    void CopyRuntimeStateFrom(const Element* src) override {
        if (auto* o = dynamic_cast<const ScrollViewer*>(src)) scrollOffset_ = o->scrollOffset_;
    }
    bool OnMouseWheel(Point p, i32 delta) override;
    WP_OBJECT_BODY(ScrollViewer)

    f32 ScrollOffset() const { return scrollOffset_; }
    void ScrollBy(f32 dy);

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;

private:
    Rect ViewportRect() const;
    f32 MaxScroll() const;
    void ClampScroll();

    f32 contentHeight_ = 0.0f;
    f32 scrollOffset_ = 0.0f;
};

} // namespace wp
