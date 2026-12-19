// 可拖分隔条：两个子元素 + 中间一条分隔线。
//
// 为什么固定两个而不是 N 个：
// 参数面板/编辑器的实际用法就是"左边树 + 右边详情"或"上面画布 + 下面日志"。
// N 个要用嵌套（Splitter 里套 Splitter），既简单又够用，还免去了"拖动第 k 条时
// 怎么重新分配所有区间"这类复杂度。
#pragma once

#include "ui/element.h"

namespace wp {

class Splitter : public Element {
public:
    // 第一块占比 0~1
    f32 ratio = 0.5f;
    // true = 上下分（分隔条水平），false = 左右分（分隔条竖直）
    bool vertical = false;
    // 分隔条厚度
    f32 thickness = 6.0f;
    // 两侧最小尺寸（拖动时不会把某一边压没）
    f32 minFirst = 40.0f;
    f32 minSecond = 40.0f;
    Color barColor = theme::Tok(ThemeToken::CardBorder);
    Color barHoverColor = theme::Tok(ThemeToken::ChipHover);

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseUp(Point p) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(Splitter)

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;

private:
    Rect BarRect() const;
    f32 BarPos(Size s) const;

    bool dragging_ = false;
    bool hoverBar_ = false;
    f32 dragStartRatio_ = 0.5f;
    f32 dragStartCoord_ = 0.0f;
};

}  // namespace wp
