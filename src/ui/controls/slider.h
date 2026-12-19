// 参数滑条：标题 + 数值 + 轨道，可拖动
#pragma once

#include "ui/element.h"

#include <string>

namespace wp {

class Slider : public Element {
public:
    std::string caption;
    std::string unit;
    f32 minimum = 0.0f;
    f32 maximum = 100.0f;
    f32 step = 0.0f; // <=0 表示连续
    f32 value = 0.0f;
    i32 decimals = 2;
    Color fill = theme::Tok(ThemeToken::SliderFill);

    // 紧凑模式：标题在左、轨道居中、数值在右，单行高度。
    // 用于工具条里的内联滑杆（C# 的 BrushRadiusPanel 就是这样，不是参数栏那种两行布局）。
    bool compact = false;

    // 竖向（P9 控件模板）：轨道从下往上，标题在上、数值在下。
    // 这是 M2 验收里"Slider 换一套模板（改成竖向）只需改 XML，不改 C++"的那条。
    // 不用做通用模板引擎 —— 参数面板要的自定义无非"换个排列方向"。
    bool vertical = false;

    // ---- 模板属性（可用 <Style><Setter> 改，不用改 C++）----
    // 轨道粗细（像素）
    f32 trackThickness = 6.0f;
    // 圆钮半径（像素）。0 = 用默认 8
    f32 thumbRadius = 8.0f;
    // 圆钮外圈颜色（默认 CardBg，深色主题下是深色描边）
    Color thumbColor = theme::Tok(ThemeToken::CardBg);

    // 值变化回调（拖动/输入都会触发）。绑定到 VM 之外的消费者时用它，
    // 比如"滑杆改笔刷半径 → 同步给画布控件"。
    std::function<void(f32)> onValueChanged;

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseUp(Point p) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(Slider)

protected:
    Size MeasureOverride(Size available) override;

private:
    Rect TrackRect() const;
    f32 ThumbR() const;
    void UpdateFromX(f32 x);
    void UpdateFromY(f32 y);

    bool dragging_ = false;
};

} // namespace wp
