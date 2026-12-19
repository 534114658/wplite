// 分段选择：等价 ComboBox 的扁平形态（参数面板常用，且不需要弹出层）
#pragma once

#include "meta/observable_list.h"
#include "ui/element.h"

#include <string>
#include <vector>

namespace wp {

class RadioGroup : public Element, public CollectionListener {
public:
    std::string caption;
    i32 selectedIndex = 0;
    Color checkedFill = theme::Tok(ThemeToken::Accent);

    // 绑定可观察集合（代码侧动态）。传入后忽略 XML 子元素；传 nullptr 解绑。
    void SetItemsSource(ObservableList* src);

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseLeave() override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(RadioGroup)

    ~RadioGroup() override;

    void OnCollectionChanged() override;

protected:
    Size MeasureOverride(Size available) override;

private:
    std::vector<std::string> ItemTexts() const;
    std::vector<Rect> Tabs() const;

    ObservableList* source_ = nullptr;
    // 鼠标悬停在哪个胶囊上（-1 = 没有）。只影响绘制的底色，不参与布局。
    i32 hoverIndex_ = -1;
};

}  // namespace wp
