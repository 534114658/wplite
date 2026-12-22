// 变高虚拟化列表（WPF ItemsControl + VirtualizingPanel + IScrollInfo 的对应物）。
//
// 和 ListBox 的分工：ListBox 只吃字符串、定高、纯绘制（上千行零控件创建）。
// 本控件吃「数据项 + 项模板（XML 片段）」：只有视口 ± cacheItems 内的项才实例化成真正的
// 元素树（可带按钮 / 折叠 / 绑定 / 子模板），其余项只保留一条高度记录（不建控件）。
//
// 关键机制（对齐 WPF ChatViewportPanel 的做法）：
//   - 高度表 heights_ 是"实测值"：已实例化的项 Measure 出来的高度回写到表里；
//     没实例化过的项用 estimatedHeight 占位。
//   - 滚动用「语义锚定」：锚点 = (anchorIndex, anchorDelta)（视口顶在锚点项内的偏移）。
//     高度回写 / 数据变化导致前缀和变化时，用锚点回投 scrollY，视口内容不跳。
//   - 实测高度与占位不一致时循环收敛（最多 4 趟），直到一轮里没有高度变化。
//   - 数据源变化：NotifyItemsChanged(prependedCount) 重新同步高度表并按锚点回投。
//
// 模板约定：itemTemplate 是一段 XML（根为单个元素）；实例化后把 item 设为该项的 DataContext
//（{Binding xxx} 直接可用）。itemTemplateSelector 优先，返回空串表示该项不渲染。
//
// 注意：鼠标点击落点命中项内部的子元素时，事件交给子元素自己处理（wplite 不做向父冒泡）；
// 项内要响应点击就放 Button / ToggleButton / Expander 等自带交互的子控件。
#pragma once
#include "ui/element.h"
#include <functional>
#include <string>
#include <vector>
namespace wp {
class VirtualListView : public Element {
public:
    // ---- 数据源（不持有数据对象，调用方保证生命周期）----
    std::function<size_t()> itemCount;
    std::function<Object*(size_t)> itemAt;
    // ---- 项模板 ----
    std::string itemTemplate;                                  // 单一模板（XML 片段）
    std::function<std::string(size_t, Object*)> itemTemplateSelector; // 按项选模板（优先）
    // ---- 尺寸 ----
    f32 itemSpacing = 0.0f;
    f32 estimatedHeight = 40.0f;   // 未实测项的占位高度
    f32 padding = 0.0f;            // 内容上下内边距
    f32 scrollbarWidth = 8.0f;     // 右侧滚动条 / 预留槽宽（内容宽度 = 宽 - 这个）
    i32 cacheItems = 6;            // 视口外上下各多实例化几项
    // ---- 操作 ----
    // 数据源变化后调用。prependedCount > 0：前面插入了 N 项（锚点随之平移，视口不动）；
    // prependedCount < 0：前面删除了 -N 项。
    void NotifyItemsChanged(i64 prependedCount = 0);
    void ScrollToTop();
    void ScrollToBottom();
    void ScrollIntoView(size_t index, bool alignTop = false);
    void SetScrollOffset(f32 y);
    f32 ScrollOffset() const { return scrollY_; }
    f32 ExtentHeight() const;
    size_t RealizedCount() const { return realized_.size(); }  // 供测试：虚拟化生效时远小于总数
    // ---- Element ----
    void Render(Painter& p) override;
    bool OnMouseWheel(Point p, i32 delta) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseUp(Point p) override;
    WP_OBJECT_BODY(VirtualListView)
protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;
private:
    struct Realized {
        size_t index = 0;
        Element* el = nullptr;
    };
    void SyncCount();                     // 高度表长度对齐 itemCount()
    void EnsurePrefix();                  // 前缀和失效则重建
    void RebuildPrefix();
    f32 ContentWidth() const;             // 项宽 = 总宽 - scrollbarWidth
    void ComputeRange(size_t& first, size_t& last) const;   // 含 cache 的待实例化区间
    void SyncRealized(size_t first, size_t last);           // 实例化/回收
    Element* CreateItem(size_t index);
    void SyncAnchorFromScroll();          // scrollY_ → (anchorIndex_, anchorDelta_)
    void ApplyScroll(f32 y);              // 设定滚动并重排（不改 stickToBottom_）
    void UpdateViewport();                // 核心：收敛实测高度 + 放置子项
    f32 MaxScroll() const;
    // ---- 状态 ----
    std::vector<f32> heights_;            // 每项高度（实测或占位）
    std::vector<f32> tops_;               // 前缀和：tops_[i] = 项 i 顶（内容坐标），size = n+1
    bool prefixDirty_ = true;
    std::vector<Realized> realized_;
    f32 scrollY_ = 0.0f;
    size_t anchorIndex_ = 0;
    f32 anchorDelta_ = 0.0f;
    bool draggingScroll_ = false;
    f32 dragGrab_ = 0.0f;                 // 拖滚动条时，抓点到 thumb 顶的距离
    // 贴底：ScrollToBottom / 底部追加时，实测高度导致前缀和变化后仍保持在底部
    //（否则"锚点不动"会把视口留在旧底部，新消息被 estimatedHeight→实测 的差值顶出去）
    bool stickToBottom_ = false;
};
} // namespace wp
