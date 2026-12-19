// 横向排列容器。
//
// 宽度分配规则（够用且可预测）：
//   - 子元素写了 width > 0  → 固定宽度
//   - 子元素没写 width      → 平分剩余宽度
// 高度默认撑满（横向布局的常见期望），可用 stretchHeight="false" 关掉。
#pragma once

#include "ui/element.h"

namespace wp {

class HStack : public Element {
public:
    f32 padding = 0.0f;
    f32 spacing = 0.0f;
    bool stretchHeight = true;

    void Render(Painter& p) override;
    WP_OBJECT_BODY(HStack)

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;

private:
    void Distribute(Size total, f32& fixedW, i32& flexCount, f32& flexW) const;
};

} // namespace wp
