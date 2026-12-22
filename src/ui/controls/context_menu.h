// 右键菜单：挂在 root->topLayer 上的浮层，不参与布局树。
//
// 用法：
//   static ContextMenu menu;
//   menu.items = { {"打开", true, false, false}, {"", true, true, false}, {"删除"} };
//   menu.onSelect = [](i32 i) { ... };   // i 是 items 下标（分隔符不触发）
//   menu.Show(root, mouseScreenPos);
//
// Item：text / enabled / separator / checked。
// 显示后：点可用项 → 回调并关闭；点分隔符或禁用项 → 不关闭也不回调；
// 点菜单外 → 宿主 DismissTopLayers() 自动关闭。
#pragma once
#include "ui/element.h"
#include <functional>
#include <string>
#include <vector>
namespace wp {
class ContextMenu : public Element {
public:
    struct Item {
        std::string text;
        bool enabled = true;
        bool separator = false;  // true = 画分隔线（text 忽略）
        bool checked = false;    // true = 文本前画 ✓
    };
    std::vector<Item> items;
    std::function<void(i32)> onSelect;
    // at：屏幕坐标（DIP）。菜单会贴着该点右下展开，碰到窗口边缘自动翻转。
    void Show(Element* root, Point at);
    void Close();
    bool IsOpen() const { return open_; }
    void RenderTopLayer(Painter& p) override;
    bool HitTestTopLayer(Point p) const override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void DismissTopLayer() override;
    WP_OBJECT_BODY(ContextMenu)
private:
    static constexpr f32 kItemHeight = 30.0f;
    static constexpr f32 kSeparatorHeight = 9.0f;
    f32 RowTop(size_t index) const;         // 项 i 的行顶（相对菜单左上角）
    f32 ComputeHeight() const;
    f32 ComputeWidth() const;
    i32 IndexAt(Point p) const;
    bool open_ = false;
    i32 hover_ = -1;
    Element* ownerRoot_ = nullptr;
};
} // namespace wp
