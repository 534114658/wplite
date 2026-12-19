// 右键菜单：挂在 root->topLayer 上的浮层，不参与布局树。
//
// 用法：
//   static ContextMenu menu;
//   menu.items = {"图片恢复", "清除 ROI"};
//   menu.onSelect = [](i32 i) { ... };
//   menu.Show(root, mouseScreenPos);
//
// 显示后：点菜单项 → 回调并关闭；点菜单外 → 宿主 DismissTopLayers() 自动关闭。
#pragma once

#include "ui/element.h"

#include <functional>
#include <string>
#include <vector>

namespace wp {

class ContextMenu : public Element {
public:
    std::vector<std::string> items;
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
    f32 ItemHeight() const { return 30.0f; }
    f32 PaddingV() const { return 4.0f; }
    f32 ComputeWidth() const;
    i32 IndexAt(Point p) const;

    bool open_ = false;
    i32 hover_ = -1;
    Element* ownerRoot_ = nullptr;
};

} // namespace wp
