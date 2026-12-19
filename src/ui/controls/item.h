// 列表类控件的静态数据项。
#pragma once

#include "ui/element.h"

#include <string>

namespace wp {

// ListBox / ComboBox / RadioGroup 的子元素：只承载数据，不参与布局和绘制。
//
// 外观由父控件统一决定 —— 同一个 Item 放进 ListBox 是导航项、放进 ComboBox 是下拉选项。
// 这正是把 items="A,B,C" 字符串换成元素的目的：数据是结构化的，不是待解析的字面量，
// 将来要加副标题、禁用态、分组头，只需给 Item 加字段，不必再发明新的分隔符。
class Item : public Element {
public:
    std::string text;
    std::string icon;   // SVG path（24 设计网格），可空

    WP_OBJECT_BODY(Item)

protected:
    Size MeasureOverride(Size) override { return Size{ 0.0f, 0.0f }; }
    void Render(Painter&) override {}
};

}  // namespace wp
