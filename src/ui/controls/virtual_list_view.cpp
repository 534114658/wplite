#include "ui/controls/virtual_list_view.h"

#include "markup/xml_loader.h"
#include "theme/theme.h"

#include <algorithm>
#include <cmath>

namespace wp {

namespace {

// —— 视口区间计算 ——
// 要求 tops_ 已就绪（size = n+1）。返回含 cache 的 [first, last]（闭区间，n==0 时 first>last）。
void ComputeRangeImpl(const std::vector<f32>& tops, const std::vector<f32>& heights, f32 scrollY, f32 viewH,
                      i32 cache, size_t& first, size_t& last) {
    const size_t n = heights.size();
    if (n == 0) {
        first = 1;
        last = 0;
        return;
    }
    size_t f = 0;
    if (scrollY > 0.0f) {
        auto it = std::upper_bound(tops.begin(), tops.begin() + static_cast<ptrdiff_t>(n), scrollY);
        f = static_cast<size_t>(it - tops.begin());
        if (f > 0) --f;
        while (f + 1 < n && tops[f] + heights[f] <= scrollY) ++f;
    }
    size_t l = n - 1;
    auto it2 = std::upper_bound(tops.begin(), tops.begin() + static_cast<ptrdiff_t>(n), scrollY + viewH);
    if (it2 != tops.begin()) l = static_cast<size_t>(it2 - tops.begin() - 1);
    if (l >= n) l = n - 1;
    if (cache > 0) {
        f = (static_cast<i32>(f) > cache) ? f - static_cast<size_t>(cache) : 0;
        l = std::min(n - 1, l + static_cast<size_t>(cache));
    }
    first = f;
    last = l;
}

} // namespace

// ---------------- 前缀和 / 高度表 ----------------

void VirtualListView::SyncCount() {
    const size_t n = itemCount ? itemCount() : 0;
    if (heights_.size() == n) return;
    // 保留已实测的高度；新出现的项用 estimatedHeight 占位
    const size_t old = heights_.size();
    heights_.resize(n, estimatedHeight);
    if (n > old) {
        for (size_t i = old; i < n; ++i) heights_[i] = estimatedHeight;
    }
    prefixDirty_ = true;
}

void VirtualListView::RebuildPrefix() {
    const size_t n = heights_.size();
    tops_.assign(n + 1, padding);
    for (size_t i = 0; i < n; ++i) {
        tops_[i + 1] = tops_[i] + heights_[i] + itemSpacing;
    }
    prefixDirty_ = false;
}

void VirtualListView::EnsurePrefix() {
    if (prefixDirty_ || tops_.size() != heights_.size() + 1) RebuildPrefix();
}

f32 VirtualListView::ExtentHeight() const {
    if (heights_.empty()) return padding * 2.0f;
    if (prefixDirty_ || tops_.size() != heights_.size() + 1) const_cast<VirtualListView*>(this)->RebuildPrefix();
    return tops_.back() - itemSpacing + padding;
}

f32 VirtualListView::MaxScroll() const {
    return std::max(0.0f, ExtentHeight() - (absBounds.h > 0.0f ? absBounds.h : 0.0f));
}

f32 VirtualListView::ContentWidth() const {
    return std::max(10.0f, absBounds.w - scrollbarWidth);
}

void VirtualListView::SyncAnchorFromScroll() {
    const size_t n = heights_.size();
    if (n == 0) {
        anchorIndex_ = 0;
        anchorDelta_ = 0.0f;
        return;
    }
    size_t idx = 0;
    auto it = std::upper_bound(tops_.begin(), tops_.begin() + static_cast<ptrdiff_t>(n), scrollY_);
    if (it != tops_.begin()) idx = static_cast<size_t>(it - tops_.begin() - 1);
    if (idx >= n) idx = n - 1;
    anchorIndex_ = idx;
    anchorDelta_ = std::max(0.0f, scrollY_ - tops_[idx]);
}

// ---------------- 实例化 / 回收 ----------------

Element* VirtualListView::CreateItem(size_t index) {
    Object* item = itemAt ? itemAt(index) : nullptr;
    const std::string tpl = itemTemplateSelector ? itemTemplateSelector(index, item) : itemTemplate;
    if (tpl.empty()) return nullptr;
    std::string err;
    std::unique_ptr<Element> root = XmlLoader::LoadFromSource(tpl, err);
    if (!root) {
        LogInfo("[vlist] 项模板解析失败（第 %zu 项）: %s", index, err.c_str());
        return nullptr;
    }
    root->SetDataContext(item);
    Element* raw = root.release();
    // 直接挂到 ownedChildren（不走 Add()）：UpdateViewport 在 Arrange 阶段被调用，
    // Add() 会再打脏标记引发多余的一轮 Measure/Arrange；这里已经由调用方安排好重排。
    raw->parent = this;
    ownedChildren.emplace_back(raw);
    return raw;
}

void VirtualListView::SyncRealized(size_t first, size_t last) {
    // 回收视口外（含 cache）的实例
    for (auto it = realized_.begin(); it != realized_.end();) {
        if (it->index < first || it->index > last) {
            if (auto owned = RemoveChild(it->el)) (void)owned;
            it = realized_.erase(it);
        } else {
            ++it;
        }
    }
    if (first > last) return;
    // 补齐区间内缺失的下标。realized_ 按 index 升序，双指针一次扫完。
    std::sort(realized_.begin(), realized_.end(),
              [](const Realized& a, const Realized& b) { return a.index < b.index; });
    size_t ri = 0;
    for (size_t i = first; i <= last; ++i) {
        while (ri < realized_.size() && realized_[ri].index < i) ++ri;
        if (ri < realized_.size() && realized_[ri].index == i) continue;
        if (Element* el = CreateItem(i)) {
            realized_.insert(realized_.begin() + static_cast<ptrdiff_t>(ri), Realized{ i, el });
            ++ri;
        }
    }
}

// ---------------- 视口收敛 ----------------

void VirtualListView::UpdateViewport() {
    if (absBounds.w <= 0.0f || absBounds.h <= 0.0f) return;
    SyncCount();
    EnsurePrefix();
    if (heights_.empty()) {
        // 没有数据：回收全部实例
        while (!realized_.empty()) {
            if (auto owned = RemoveChild(realized_.back().el)) (void)owned;
            realized_.pop_back();
        }
        scrollY_ = 0.0f;
        return;
    }
    // 锚点钳制
    anchorIndex_ = std::min(anchorIndex_, heights_.size() - 1);
    anchorDelta_ = std::clamp(anchorDelta_, 0.0f, std::max(0.0f, heights_[anchorIndex_]));

    const f32 w = ContentWidth();
    for (int pass = 0; pass < 4; ++pass) {
        if (stickToBottom_) {
            scrollY_ = MaxScroll();
        } else {
            scrollY_ = std::clamp(tops_[anchorIndex_] + anchorDelta_, 0.0f, MaxScroll());
        }
        size_t first = 0, last = 0;
        ComputeRangeImpl(tops_, heights_, scrollY_, absBounds.h, cacheItems, first, last);
        SyncRealized(first, last);

        bool heightChanged = false;
        for (auto& r : realized_) {
            const Size ms = r.el->Measure(Size{ w, 1.0e6f });
            const f32 h = std::min(1.0e5f, std::max(0.0f, ms.h));
            if (std::fabs(h - heights_[r.index]) > 0.5f) {
                heights_[r.index] = h;
                heightChanged = true;
            }
        }
        if (!heightChanged) break;
        // 实测高度改写 → 前缀和变了：锚点回投（scrollY_ 在下一趟开头按锚点重算）
        RebuildPrefix();
    }
    // 收敛完成后把锚点对齐回最终 scrollY（贴底时位置是我们主动设的、不是锚点回投来的）
    scrollY_ = std::clamp(scrollY_, 0.0f, MaxScroll());
    SyncAnchorFromScroll();

    // 放置
    for (auto& r : realized_) {
        const f32 y = absBounds.y + tops_[r.index] - scrollY_;
        r.el->Arrange(Rect{ absBounds.x, y, w, heights_[r.index] });
    }
}

// ---------------- 公共操作 ----------------

void VirtualListView::NotifyItemsChanged(i64 prependedCount) {
    if (prependedCount != 0) {
        // 锚点随插入/删除平移（视口内容保持不动）
        const i64 shifted = static_cast<i64>(anchorIndex_) + prependedCount;
        anchorIndex_ = shifted < 0 ? 0 : static_cast<size_t>(shifted);
        // 高度表同样平移：前面插入的项高度未知（占位），超范围丢弃
        if (prependedCount > 0) {
            const size_t add = static_cast<size_t>(prependedCount);
            heights_.insert(heights_.begin(), add, estimatedHeight);
        } else if (prependedCount < 0) {
            const size_t del = std::min(heights_.size(), static_cast<size_t>(-prependedCount));
            heights_.erase(heights_.begin(), heights_.begin() + static_cast<ptrdiff_t>(del));
        }
    }
    SyncCount();   // 对齐新的总数（保留旧高度）
    prefixDirty_ = true;
    UpdateViewport();
    InvalidateMeasure();
    InvalidateVisual();
}

void VirtualListView::ApplyScroll(f32 y) {
    SyncCount();
    EnsurePrefix();
    scrollY_ = std::clamp(y, 0.0f, MaxScroll());
    SyncAnchorFromScroll();
    UpdateViewport();
    InvalidateVisual();
}

void VirtualListView::SetScrollOffset(f32 y) {
    stickToBottom_ = false;   // 用户/程序显式滚动 = 不再贴底
    ApplyScroll(y);
}

void VirtualListView::ScrollToTop() { SetScrollOffset(0.0f); }

void VirtualListView::ScrollToBottom() {
    SyncCount();
    EnsurePrefix();
    stickToBottom_ = true;    // 贴底：实测高度改写前缀和之后仍停在底部
    ApplyScroll(MaxScroll());
}

void VirtualListView::ScrollIntoView(size_t index, bool alignTop) {
    SyncCount();
    EnsurePrefix();
    if (heights_.empty()) return;
    if (index >= heights_.size()) index = heights_.size() - 1;
    const f32 top = tops_[index];
    const f32 bottom = top + heights_[index];
    const f32 viewH = absBounds.h > 0.0f ? absBounds.h : 0.0f;
    f32 target = scrollY_;
    if (alignTop || top < scrollY_) target = top;
    else if (bottom > scrollY_ + viewH) target = bottom - viewH;
    SetScrollOffset(target);
}

// ---------------- Element 覆写 ----------------

Size VirtualListView::MeasureOverride(Size available) {
    const f32 w = available.w > 0.0f ? available.w : 300.0f;
    EnsurePrefix();
    const f32 extent = ExtentHeight();
    const f32 h = available.h > 0.0f ? std::min(extent, available.h) : extent;
    return Size{ w, h };
}

void VirtualListView::ArrangeOverride(Size) { UpdateViewport(); }

void VirtualListView::Render(Painter& p) {
    RenderBackground(p);
    p.PushClip(absBounds);
    for (auto& r : realized_) {
        if (r.el && r.el->visible) r.el->Render(p);
    }
    p.PopClip();

    // 滚动条（只有内容超出视口才画)
    const f32 extent = ExtentHeight();
    const f32 viewH = absBounds.h;
    if (extent > viewH + 0.5f && viewH > 0.0f) {
        const f32 maxScroll = extent - viewH;
        const f32 trackH = viewH;
        const f32 thumbH = std::max(24.0f, trackH * viewH / extent);
        const f32 thumbY = absBounds.y + (trackH - thumbH) * (maxScroll > 0.0f ? scrollY_ / maxScroll : 0.0f);
        const Rect track{ absBounds.Right() - scrollbarWidth, absBounds.y, scrollbarWidth, trackH };
        p.FillRoundRect(track, scrollbarWidth * 0.5f, theme::Tok(ThemeToken::Track));
        p.FillRoundRect(Rect{ track.x, thumbY, scrollbarWidth, thumbH }, scrollbarWidth * 0.5f,
                        theme::Tok(ThemeToken::TextMuted));
    }
}

bool VirtualListView::OnMouseWheel(Point, i32 delta) {
    if (MaxScroll() <= 0.0f) return false;   // 没有可滚的：不消费，让外层滚动
    SetScrollOffset(scrollY_ - static_cast<f32>(delta) / 120.0f * 64.0f);
    return true;
}

bool VirtualListView::OnMouseDown(Point p) {
    const f32 extent = ExtentHeight();
    if (extent <= absBounds.h + 0.5f) return false;
    // 只接滚动条区域的按下（项内子元素覆盖的区域走它们自己的 OnMouseDown）
    if (p.x < absBounds.Right() - scrollbarWidth) return false;
    const f32 maxScroll = extent - absBounds.h;
    if (maxScroll <= 0.0f) return false;
    draggingScroll_ = true;
    const f32 thumbH = std::max(24.0f, absBounds.h * absBounds.h / extent);
    const f32 trackH = absBounds.h - thumbH;
    const f32 thumbTop = absBounds.y + trackH * (scrollY_ / maxScroll);
    if (p.y >= thumbTop && p.y <= thumbTop + thumbH) {
        dragGrab_ = p.y - thumbTop;   // 抓住 thumb 拖
    } else {
        // 点轨道：thumb 中心跳到点击位置
        dragGrab_ = thumbH * 0.5f;
        const f32 t = std::clamp((p.y - absBounds.y - dragGrab_) / std::max(1.0f, trackH), 0.0f, 1.0f);
        SetScrollOffset(t * maxScroll);
    }
    return true;
}

void VirtualListView::OnMouseMove(Point p, bool dragging) {
    if (!draggingScroll_ || !dragging) return;
    const f32 extent = ExtentHeight();
    const f32 maxScroll = std::max(0.0f, extent - absBounds.h);
    if (maxScroll <= 0.0f) return;
    const f32 thumbH = std::max(24.0f, absBounds.h * absBounds.h / extent);
    const f32 trackH = std::max(1.0f, absBounds.h - thumbH);
    const f32 t = std::clamp((p.y - absBounds.y - dragGrab_) / trackH, 0.0f, 1.0f);
    SetScrollOffset(t * maxScroll);
}

void VirtualListView::OnMouseUp(Point) { draggingScroll_ = false; }

WP_TYPE_BEGIN(VirtualListView, "VirtualListView", Element)
    WP_PROP(ti, VirtualListView, "itemSpacing", itemSpacing, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, VirtualListView, "estimatedHeight", estimatedHeight, wp::Value::From(40.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, VirtualListView, "padding", padding, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, VirtualListView, "cacheItems", cacheItems, wp::Value::From(i32{ 6 }), wp::Prop_None);
    WP_PROP(ti, VirtualListView, "scrollbarWidth", scrollbarWidth, wp::Value::From(8.0f), wp::Prop_AffectsMeasure);
WP_TYPE_END()

} // namespace wp
