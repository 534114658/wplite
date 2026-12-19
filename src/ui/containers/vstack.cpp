#include "ui/containers/vstack.h"

#include "ui/controls/text_block.h"

#include <algorithm>

namespace wp {

VStack::~VStack() {
    if (source_) source_->Unsubscribe(this);
}

void VStack::SetItemsSource(ObservableList* src) {
    if (source_ == src) return;
    if (source_) source_->Unsubscribe(this);
    source_ = src;
    if (source_) source_->Subscribe(this);
    OnCollectionChanged();
}

void VStack::OnCollectionChanged() {
    if (!source_) return;
    // 整树重建而不是增量 diff：集合小（几十项）时 diff 的复杂度和出错面
    // 远大于重建成本；真要上千项，正确做法是虚拟化，不是给 diff 打补丁。
    // 注意：这会清掉 XML 里静态声明的子元素 —— SetItemsSource 与静态子元素二选一，
    // 同时用属于调用方错误，以数据源为准。
    ClearChildren();
    for (const auto& s : source_->Items()) {
        auto* tb = new TextBlock();
        tb->text = s;
        Add(tb);
    }
    InvalidateMeasure();
    InvalidateVisual();
}

Size VStack::MeasureOverride(Size available) {
    const f32 innerW = available.w > 0.0f ? std::max(0.0f, available.w - padding * 2.0f) : 0.0f;
    f32 h = 0.0f;
    bool first = true;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const Size cs = c->Measure(Size{ innerW, 1.0e6f });
        if (!first) h += spacing;
        h += cs.h;
        first = false;
    }
    return Size{ available.w > 0.0f ? available.w : innerW + padding * 2.0f, h + padding * 2.0f };
}

void VStack::ArrangeOverride(Size finalSize) {
    const f32 innerW = std::max(0.0f, finalSize.w - padding * 2.0f);
    f32 y = absBounds.y + padding;
    bool first = true;
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        if (!first) y += spacing;
        const f32 h = c->desiredSize.h;
        c->Arrange(Rect{ absBounds.x + padding, y, c->width > 0.0f ? c->width : innerW, h });
        y += h;
        first = false;
    }
}

void VStack::Render(Painter& p) {
    RenderBackground(p);
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
}

WP_TYPE_BEGIN(VStack, "VStack", Element)
    WP_PROP(ti, VStack, "padding", padding, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, VStack, "spacing", spacing, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
WP_TYPE_END()

} // namespace wp
