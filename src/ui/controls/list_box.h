// 列表：竖向（侧栏导航）或横向（顶部 tab / 分段导航）。
// 选中变化通过 onSelectionChanged 通知（属性 selectedIndex 也会同步，双向绑定照样生效）。
//
// 数据来源有两种，二选一：
//   1. XML 静态项：<ListBox><Item text="测速" icon="..."/></ListBox>
//   2. 代码动态源：SetItemsSource(&list)，集合变化自动重新测量/绘制
#pragma once

#include "meta/observable_list.h"
#include "ui/element.h"

#include <functional>
#include <string>
#include <vector>

namespace wp {

class ListBox : public Element, public CollectionListener {
public:
    i32 selectedIndex = 0;
    // vertical = 竖向侧栏（默认）；horizontal = 横向等分（顶部 tab / 步骤导航）
    std::string orientation = "vertical";
    f32 itemHeight = 36.0f;
    f32 padding = 6.0f;
    f32 spacing = 2.0f;
    f32 fontSize = 13.5f;
    Color accentText = theme::Tok(ThemeToken::AccentText);
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    Color hoverBackground = theme::Tok(ThemeToken::ChipHover);

    // 用户点击换了选中项时回调（程序改 selectedIndex 不触发，避免循环）
    std::function<void(i32)> onSelectionChanged;

    // 绑定可观察集合。传入后忽略 XML 子元素（两者同时存在是调用方的错，取数据源）。
    // 传 nullptr 解绑。
    void SetItemsSource(ObservableList* src);

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(ListBox)

    ~ListBox() override;

    i32 ItemCount() const;

    void OnCollectionChanged() override;
    void CopyRuntimeStateFrom(const Element* src) override {
        if (auto* o = dynamic_cast<const ListBox*>(src)) selectedIndex = o->selectedIndex;
    }

protected:
    Size MeasureOverride(Size available) override;

private:
    // 返回 const 引用而不是值：10000 行时每帧拷贝 10000 个 std::string 是致命的
    // （实测点「10000 行」直接卡死）。有数据源时直接引用源的 items_；
    // 走 XML 子元素时才用缓存，缓存由 InvalidateItemCache() 失效。
    const std::vector<std::string>& ItemTexts() const;
    const std::vector<std::string>& ItemIcons() const;
    void InvalidateItemCache() const { itemCacheValid_ = false; }
    void EnsureItemCache() const;
    Rect ItemRect(i32 index) const;
    bool IsHorizontal() const { return orientation == "horizontal"; }

    ObservableList* source_ = nullptr;
    mutable std::vector<std::string> textsCache_;
    mutable std::vector<std::string> iconsCache_;
    mutable bool itemCacheValid_ = false;
    i32 hoverIndex_ = -1;
};

}  // namespace wp
