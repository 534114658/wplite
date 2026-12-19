// 模态遮罩：铺满窗口的半透明层，挡在下面所有元素之上。
//
// 它就是一个普通 Element + topLayer，没有额外的"模态管理器"——
// topLayer 的命中测试本来就优先于主树（见 Window 的 WM_LBUTTONDOWN），
// 所以遮罩一旦进 topLayer，下层控件自然收不到点击。这就是模态的全部语义。
//
// 不做"可嵌套的模态栈"：当前所有场景都是"弹一个遮罩 + 里面放内容"，
// 嵌套模态是另一个量级的设计（焦点迁移、Esc 层级、销毁顺序）。
#pragma once

#include "ui/element.h"

namespace wp {

class ModalOverlay : public Element {
public:
    // 遮罩色。默认黑 45%：够暗能压住底层，又能看见里面还有东西。
    Color maskColor = Color{ 0.0f, 0.0f, 0.0f, 0.45f };
    // true = 点遮罩空白处关闭（点内容不关）
    bool dismissOnClick = true;
    // 点空白处关闭时回调（让调用方能更新状态、做清理）
    std::function<void()> onDismissed;

    void Show();
    void Hide();
    bool IsShown() const { return shown_; }

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    // 必须重写：Window 的命中测试先问 topLayer，问不到就往下传给主树，
    // 于是"点遮罩空白处"实际点到了底下的 VStack，遮罩永远关不掉（实测过）。
    bool HitTestTopLayer(Point p) const override;

    WP_OBJECT_BODY(ModalOverlay)

protected:
    Size MeasureOverride(Size available) override;

private:
    bool shown_ = false;
};

}  // namespace wp
