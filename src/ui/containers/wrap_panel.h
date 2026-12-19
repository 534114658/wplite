// 流式容器：子元素按行排，一行放不下就换行。
//
// 用途：状态灯墙、标签流、图标网格。这些都是"数量不定、每项尺寸不大"的内容，
// 用 VStack 会一行一个太浪费横向空间，用 HStack 会挤成一坨。
#pragma once

#include "ui/element.h"

namespace wp {

class WrapPanel : public Element {
public:
    f32 padding = 0.0f;
    f32 spacing = 6.0f;       // 同一行内的水平间距
    f32 lineSpacing = 6.0f;   // 行间距
    // >0 时强制每行宽度（用于"每行固定 N 个"的格子）
    f32 itemWidth = 0.0f;
    f32 itemHeight = 0.0f;

    void Render(Painter& p) override;
    WP_OBJECT_BODY(WrapPanel)

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;
};

}  // namespace wp
