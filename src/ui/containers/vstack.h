// 纵向堆叠容器
#pragma once

#include "meta/observable_list.h"
#include "ui/element.h"

namespace wp {

class VStack : public Element, public CollectionListener {
public:
    f32 padding = 0.0f;
    f32 spacing = 0.0f;

    // 绑定集合：集合里每项生成一个 TextBlock 子元素，增删改立刻重建。
    // 这是"数据驱动容器"的最小完整形态 —— 工业测量类界面里大量 `ItemsControl` + `DataTemplate`
    // 的实际用法就是"一列字符串变一列文本行"，先把这个跑通。
    // 要自定义每项的控件类型，等真有需求再加 factory（现在加等于提前抽象）。
    void SetItemsSource(ObservableList* src);

    void Render(Painter& p) override;
    WP_OBJECT_BODY(VStack)

    ~VStack() override;

    void OnCollectionChanged() override;

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;

private:
    ObservableList* source_ = nullptr;
};

} // namespace wp
