#include "ui/containers/modal_overlay.h"

namespace wp {

Size ModalOverlay::MeasureOverride(Size available) {
    (void)available;
    // 不占布局空间：它是一个"覆盖层"，尺寸在 Show() 时直接取根元素的 bounds。
    // 返回 available 会让它把父容器的剩余高度全吃掉（实测：VStack 里放一个遮罩，
    // 后面所有控件都被挤到看不见的地方）。
    return Size{};
}

void ModalOverlay::Show() {
    if (shown_) return;
    shown_ = true;
    // 铺满根元素：遮罩必须盖住整个窗口，而不是父容器给的那一块
    if (Element* r = Root()) absBounds = r->absBounds;
    PushTopLayer();
    InvalidateVisual();
}

void ModalOverlay::Hide() {
    if (!shown_) return;
    shown_ = false;
    visible = false;
    PopTopLayer();
    InvalidateVisual();
}

void ModalOverlay::Render(Painter& p) {
    if (!shown_) return;
    // 实时取根元素的 bounds，不信自己那份 absBounds —— 遮罩的 Measure 返回 0（不占布局），
    // 所以每次 Relayout 都会把它 Arrange 成 0x0，Show() 里设的尺寸随后就被冲掉。
    // 遮罩的几何本来就是"窗口多大我多大"，直接从根算最可靠。
    Rect b = absBounds;
    if (Element* r = Root()) b = r->absBounds;
    if (b.w > 0.0f && b.h > 0.0f) p.FillRect(b, maskColor);
}

bool ModalOverlay::HitTestTopLayer(Point p) const {
    if (!shown_) return false;
    Rect b = absBounds;
    if (const Element* r = Root()) b = r->absBounds;
    return b.Contains(p);
}

bool ModalOverlay::OnMouseDown(Point p) {
    if (!shown_) return false;
    (void)p;
    // 点在遮罩本体（不是子元素）上：关闭
    if (dismissOnClick) {
        Hide();
        if (onDismissed) onDismissed();
        return true;
    }
    return true;  // 无论如何都吃掉这次点击，不往下传
}

WP_TYPE_BEGIN(ModalOverlay, "ModalOverlay", Element)
    WP_PROP(ti, ModalOverlay, "dismissOnClick", dismissOnClick, wp::Value::From(true), wp::Prop_None);
WP_TYPE_END()

}  // namespace wp
