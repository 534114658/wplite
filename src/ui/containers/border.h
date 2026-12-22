// 边框容器（WPF Border 对应物）：单子内容 + 背景 / 描边 / 圆角 / 内边距，
// 并把子内容按圆角裁切（缩略图圆角、卡片圆角）。
#pragma once
#include "ui/element.h"
namespace wp {
class Border : public Element {
public:
    f32 padding = 0.0f;
    Border() {
        backgroundVisible = true;
        borderWidth = 1.0f;
        cornerRadius = 6.0f;
    }
    void Render(Painter& p) override;
    WP_OBJECT_BODY(Border)
protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;
};
} // namespace wp
