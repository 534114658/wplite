// 下拉框：点击展开浮层列表（topLayer），选中后收起，点外部关闭
#pragma once

#include "meta/observable_list.h"
#include "ui/element.h"

#include <string>
#include <vector>

namespace wp {

class ComboBox : public Element, public CollectionListener {
public:
    std::string caption;
    i32 selectedIndex = 0;
    Color highlight = theme::Tok(ThemeToken::Accent);

    // 绑定可观察集合（代码侧动态）。传入后忽略 XML 子元素；传 nullptr 解绑。
    void SetItemsSource(ObservableList* src);

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    bool WantsHandCursor(Point p) const override;
    bool HitTestTopLayer(Point p) const override;
    void RenderTopLayer(Painter& p) override;
    void DismissTopLayer() override;
    WP_OBJECT_BODY(ComboBox)

    ~ComboBox() override;

    void OnCollectionChanged() override;

protected:
    Size MeasureOverride(Size available) override;

private:
    std::vector<std::string> ItemTexts() const;
    Rect ChipRect() const;
    Rect ListRect() const;
    Rect ItemRect(i32 index) const;

    ObservableList* source_ = nullptr;
    bool expanded_ = false;
    // 关闭时刻（毫秒）：window 点外部时先 DismissTopLayers 再继续派发同一个点击，
    // 落回自己身上会"关掉又重开"——150ms 内拦住（和 DatePicker 同一套语义）。
    long long dismissedAtMs_ = 0;
    i32 hoverIndex_ = -1;
};

}  // namespace wp
