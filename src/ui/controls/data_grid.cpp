#include "ui/controls/data_grid.h"

#include "core/base.h"
#include "platform/win32/window.h"
#include "theme/theme.h"
#include "ui/controls/item.h"
#include "ui/controls/text_box.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace wp {

namespace {
constexpr f32 kCellPadding = 10.0f;
// 双击阈值（Windows 系统默认 500ms，取 400 稍紧一点：工业场景双击偏快）
constexpr long long kDoubleClickMs = 400;
// VK_RETURN / VK_ESCAPE 的字面值：本文件不 include windows.h——它的 DrawText 宏
// 会把 Painter::DrawText 替换成不存在的 DrawTextW（踩过一次）。
constexpr i32 kVkReturn = 0x0D;
constexpr i32 kVkEscape = 0x1B;

// 单元格内容按 '\t' 切；少给的补空，多给的截断 —— 行数据不整齐时不应该崩或错位。
std::vector<std::string> SplitCells(const std::string& row) {
    std::vector<std::string> out;
    std::string cur;
    for (char ch : row) {
        if (ch == '\t') {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    out.push_back(cur);
    return out;
}

// 单元格编辑器：TextBox 子类，只改两件事——Enter/Esc 交给 DataGrid，
// 其余编辑行为（光标/选区/输入法/粘贴）复用 TextBox，一行都不重写。
class CellEditor final : public TextBox {
public:
    std::function<void()> onCommit;
    std::function<void()> onCancel;

    CellEditor() {
        numeric = false;
        background = theme::Tok(ThemeToken::ChipBg);
    }

    bool OnKeyDown(i32 vk) override {
        if (vk == kVkReturn) {  // 覆盖 TextBox 的"提交到自己 text"语义：回写给数据源
            if (onCommit) onCommit();
            return true;
        }
        if (vk == kVkEscape) {
            if (onCancel) onCancel();
            return true;
        }
        return TextBox::OnKeyDown(vk);
    }
};
} // namespace

DataGrid::~DataGrid() {
    if (source_) source_->Unsubscribe(this);
}

void DataGrid::SetItemsSource(ObservableList* src) {
    if (source_ == src) return;
    if (source_) source_->Unsubscribe(this);
    source_ = src;
    if (source_) source_->Subscribe(this);
    OnCollectionChanged();
}

void DataGrid::CopyRuntimeStateFrom(const Element* src) {
    auto* o = dynamic_cast<const DataGrid*>(src);
    if (!o) return;
    selectedIndex = o->selectedIndex;
    scrollOffset_ = o->scrollOffset_;
}
void DataGrid::OnCollectionChanged() {
    // 行数变化时编辑目标可能已经不存在（删行/整体替换）——直接取消编辑，
    // 不要让编辑框指向一个不存在的单元格。
    if (IsEditing()) CancelEdit();
    const i32 n = RowCount();
    if (selectedIndex >= n) selectedIndex = n - 1;
    // 行变少后滚动位置可能越过内容末尾，夹回去，否则会看到大片空白
    scrollOffset_ = std::clamp(scrollOffset_, 0.0f, MaxScroll());
    InvalidateMeasure();
    InvalidateVisual();
}

// ==================== 编辑态 ====================

Rect DataGrid::CellRect(i32 row, i32 col) const {
    const Rect r = RowRect(row);
    return Rect{ ColX(col), r.y, ColW(col), rowHeight };
}

i32 DataGrid::ColAtX(f32 x) const {
    EnsureColumns();
    if (cols_.empty()) return -1;
    for (i32 c = 0; c < static_cast<i32>(cols_.size()); ++c) {
        const f32 cx = ColX(c);
        const f32 cw = ColW(c);
        if (x >= cx && x < cx + cw) return c;
    }
    return -1;
}

void DataGrid::EnsureEditBox() {
    if (editBox_) return;
    auto ed = std::make_unique<CellEditor>();
    auto* raw = static_cast<CellEditor*>(ed.get());
    raw->onCommit = [this] { CommitEdit(); };
    raw->onCancel = [this] { CancelEdit(); };
    raw->fontSize = fontSize;
    raw->visible = false;
    editBox_ = raw;
    Add(ed.release());
}

void DataGrid::BeginEdit(i32 row, i32 col) {
    if (row < 0 || col < 0) return;
    EnsureEditBox();
    EnsureColumns();
    if (col >= static_cast<i32>(cols_.size())) return;

    const std::vector<std::string> cells = RowAt(row);
    const std::string origin = col < static_cast<i32>(cells.size()) ? cells[static_cast<size_t>(col)] : std::string();

    editingRow_ = row;
    editingCol_ = col;
    editBox_->text = origin;
    editBox_->visible = true;
    // 定位到单元格（绝对坐标；DataGrid 不是容器，Arrange 不会重排子元素，手动定即可）
    const Rect r = CellRect(row, col);
    editBox_->Arrange(Rect{ r.x + 1.0f, r.y + 1.0f, std::max(24.0f, r.w - 2.0f), r.h - 2.0f });
    // 顺序要紧：先转焦点（WM_CHAR 才会流进编辑框），再全选——
    // 焦点转移路径里的 SetFocused/SetBounds 会动光标状态，全选放最后才不被覆盖。
    Window::RequestFocus(editBox_);
    editBox_->SelectAll();  // 双击进编辑 = 全选（和 WPF/记事本一致）
    InvalidateVisual();
}

void DataGrid::CommitEdit() {
    if (!IsEditing()) return;
    const i32 row = editingRow_;
    const i32 col = editingCol_;
    std::string value;
    if (editBox_) value = editBox_->text;
    EndEdit(true);
    WriteCell(row, col, value);
    if (onCellEdited) onCellEdited(row, col, value);
}

void DataGrid::CancelEdit() {
    if (!IsEditing()) return;
    EndEdit(false);
}

void DataGrid::EndEdit(bool /*commit*/) {
    editingRow_ = -1;
    editingCol_ = -1;
    if (editBox_) {
        editBox_->visible = false;
        editBox_->text.clear();
    }
    InvalidateVisual();
}

void DataGrid::WriteCell(i32 row, i32 col, const std::string& value) {
    if (!source_ || row < 0 || col < 0) return;
    const auto& items = source_->Items();
    if (row >= static_cast<i32>(items.size())) return;
    std::string line = items[static_cast<size_t>(row)];
    std::vector<std::string> cells = SplitCells(line);
    // 列不够就补空列（编辑可能是该行第一次出现这一列）
    while (static_cast<i32>(cells.size()) <= col) cells.emplace_back();
    cells[static_cast<size_t>(col)] = value;
    std::string rebuilt;
    for (size_t i = 0; i < cells.size(); ++i) {
        if (i) rebuilt.push_back('\t');
        rebuilt += cells[i];
    }
    // 回写数据源：SetItem 会 Notify → 绑同一集合的所有视图（其他 DataGrid/VStack/ListBox）自动刷新
    source_->SetItem(static_cast<size_t>(row), std::move(rebuilt));
}

i32 DataGrid::RowCount() const {
    if (source_) return static_cast<i32>(source_->Count());
    i32 n = 0;
    for (auto& c : ownedChildren) {
        if (dynamic_cast<Item*>(c.get())) ++n;
    }
    return n;
}

std::vector<std::string> DataGrid::RowAt(i32 index) const {
    if (index < 0 || index >= RowCount()) return {};
    if (source_) return SplitCells(source_->Items()[static_cast<size_t>(index)]);

    // XML 静态行：<Item text="a&#9;b&#9;c"/> —— 用 '\t' 分隔单元格
    i32 i = 0;
    for (auto& c : ownedChildren) {
        if (auto* it = dynamic_cast<Item*>(c.get())) {
            if (i == index) return SplitCells(it->text);
            ++i;
        }
    }
    return {};
}

Size DataGrid::MeasureOverride(Size available) {
    // 宽度铺满（表格天然要占满），高度 = 表头 + 所有行（超出的由外层或自身滚动处理）
    const f32 w = available.w > 0.0f ? available.w : 420.0f;
    const i32 n = std::max(0, RowCount());
    return Size{ w, headerHeight + static_cast<f32>(n) * rowHeight };
}

Rect DataGrid::HeaderRect() const {
    return Rect{ absBounds.x, absBounds.y, absBounds.w, headerHeight };
}

Rect DataGrid::BodyRect() const {
    return Rect{ absBounds.x, absBounds.y + headerHeight,
                 absBounds.w, std::max(0.0f, absBounds.h - headerHeight) };
}

Rect DataGrid::RowRect(i32 index) const {
    const Rect body = BodyRect();
    return Rect{ body.x, body.y + static_cast<f32>(index) * rowHeight - scrollOffset_, body.w, rowHeight };
}

void DataGrid::EnsureColumns() const {
    // 用原始字符串做缓存键：属性可能被热重载改变，改了就重新解析
    const std::string key = columnTitles + "|" + columnWidths;
    if (key == colsFrom_) return;
    colsFrom_ = key;
    cols_.clear();

    const std::vector<std::string> titles = ui::SplitList(columnTitles);
    const std::vector<std::string> widths = ui::SplitList(columnWidths);
    cols_.reserve(titles.size());
    for (size_t i = 0; i < titles.size(); ++i) {
        Column c;
        c.title = titles[i];
        if (i < widths.size()) {
            const std::string& w = widths[i];
            if (w == "*") {
                c.stretch = true;
            } else {
                // 认不出的宽度按 stretch 处理，不要因为写错一个字符就整列消失
                c.width = static_cast<f32>(std::atof(w.c_str()));
                c.stretch = !(c.width > 0.0f);
                if (c.stretch) c.width = 0.0f;
            }
        } else {
            c.stretch = true;
        }
        cols_.push_back(std::move(c));
    }
}

f32 DataGrid::ColX(i32 col) const {
    EnsureColumns();
    f32 x = absBounds.x;
    for (i32 i = 0; i < col && i < static_cast<i32>(cols_.size()); ++i) x += ColW(i);
    return x;
}

f32 DataGrid::ColW(i32 col) const {
    EnsureColumns();
    if (col < 0 || col >= static_cast<i32>(cols_.size())) return 0.0f;
    const Column& c = cols_[static_cast<size_t>(col)];
    if (!c.stretch && c.width > 0.0f) return c.width;

    // stretch 列：总宽减去所有固定列后，按 stretch 列数均分
    f32 fixed = 0.0f;
    i32 stretchCount = 0;
    for (const auto& cc : cols_) {
        if (cc.stretch || cc.width <= 0.0f) ++stretchCount;
        else fixed += cc.width;
    }
    if (stretchCount <= 0) return 0.0f;
    return std::max(0.0f, (absBounds.w - fixed) / static_cast<f32>(stretchCount));
}

f32 DataGrid::MaxScroll() const {
    const f32 content = static_cast<f32>(std::max(0, RowCount())) * rowHeight;
    return std::max(0.0f, content - BodyRect().h);
}

i32 DataGrid::RowAtY(f32 y) const {
    const Rect body = BodyRect();
    if (y < body.y || y > body.y + body.h) return -1;
    const f32 local = y - body.y + scrollOffset_;
    const i32 idx = static_cast<i32>(local / std::max(1.0f, rowHeight));
    return (idx >= 0 && idx < RowCount()) ? idx : -1;
}

void DataGrid::Render(Painter& p) {
    RenderBackground(p);
    if (EnsureColumns(), cols_.empty()) return;

    const i32 n = RowCount();

    // ---- 表头 ----
    const Rect hdr = HeaderRect();
    p.FillRect(hdr, headerBackground);
    for (i32 c = 0; c < static_cast<i32>(cols_.size()); ++c) {
        const f32 w = ColW(c);
        if (w <= 0.0f) continue;
        if (auto t = ui::MakeText(cols_[static_cast<size_t>(c)].title, fontSize, true, 0.0f)) {
            p.DrawText(*t, Rect{ ColX(c) + kCellPadding, hdr.y, w - kCellPadding * 2.0f, hdr.h },
                       headerForeground, HAlign::Left, VAlign::Middle);
        }
    }
    p.StrokeLine(Point{ hdr.x, hdr.y + hdr.h }, Point{ hdr.x + hdr.w, hdr.y + hdr.h }, gridLine, 1.0f);

    // ---- 数据行（裁剪到 body 区，滚动时才不会画到表头上）----
    const Rect body = BodyRect();
    for (i32 r = 0; r < n; ++r) {
        const Rect row = RowRect(r);
        if (row.y + row.h < body.y) continue;      // 完全在视口上方
        if (row.y > body.y + body.h) break;        // 完全在视口下方

        const bool sel = (r == selectedIndex);
        if (sel) {
            p.FillRect(Rect{ body.x, row.y, body.w, row.h }, selectedBackground);
        } else if ((r % 2) == 1 && alternateBackground.a > 0.001f) {
            p.FillRect(Rect{ body.x, row.y, body.w, row.h }, alternateBackground);
        }

        const std::vector<std::string> cells = RowAt(r);
        for (i32 c = 0; c < static_cast<i32>(cols_.size()); ++c) {
            const f32 w = ColW(c);
            if (w <= 0.0f) continue;
            const std::string& v = c < static_cast<i32>(cells.size()) ? cells[static_cast<size_t>(c)] : std::string();
            if (v.empty()) continue;
            if (auto t = ui::MakeText(v, fontSize, sel, 0.0f)) {
                p.DrawText(*t, Rect{ ColX(c) + kCellPadding, row.y, w - kCellPadding * 2.0f, row.h },
                           foreground, HAlign::Left, VAlign::Middle);
            }
        }
        p.StrokeLine(Point{ body.x, row.y + row.h }, Point{ body.x + body.w, row.y + row.h }, gridLine, 0.5f);
    }

    if (n == 0) {
        if (auto t = ui::MakeText("暂无数据", fontSize, false, 0.0f)) {
            p.DrawText(*t, body, emptyText, HAlign::Center, VAlign::Middle);
        }
    }

    // 内容超出视口时画一条滚动指示（细thumb，右侧）
    const f32 maxScroll = MaxScroll();
    if (maxScroll > 0.5f && body.h > 1.0f) {
        const f32 trackH = body.h;
        const f32 thumbH = std::max(24.0f, trackH * (trackH / (trackH + maxScroll)));
        const f32 trackY = body.y;
        const f32 thumbY = trackY + (trackH - thumbH) * (scrollOffset_ / maxScroll);
        p.FillRoundRect(Rect{ body.x + body.w - 5.0f, thumbY, 3.0f, thumbH }, 1.5f, gridLine);
    }

    // 编辑框（TextBox 子元素；DataGrid 不是容器，子元素不参与布局，由 BeginEdit 手动定位）。
    // 最后画：压住表格线和选中底色。
    if (editBox_ && editBox_->visible) editBox_->Render(p);
}

bool DataGrid::OnMouseDown(Point p) {
    const i32 idx = RowAtY(p.y);
    if (idx < 0) return false;

    const i32 col = ColAtX(p.x);
    const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    // 双击检测（同行同列、间隔内）
    const bool inTime = lastDownMs_ != 0 && (now - lastDownMs_) <= kDoubleClickMs;
    const bool sameCell = inTime && idx == lastDownRow_ && col >= 0 && col == lastDownCol_;
    lastDownMs_ = now;
    lastDownRow_ = idx;
    lastDownCol_ = col;

    if (idx != selectedIndex) {
        selectedIndex = idx;
        InvalidateVisual();
        if (onSelectionChanged) onSelectionChanged(selectedIndex);
    }

    if (sameCell) {
        if (editable && col >= 0) {
            BeginEdit(idx, col);
        } else if (onRowDoubleClick) {
            onRowDoubleClick(idx);
        }
        lastDownMs_ = 0;  // 双击后重置，避免三连击触发三次
        return true;
    }
    return true;
}

bool DataGrid::OnRightMouseDown(Point p) {
    const i32 idx = RowAtY(p.y);
    if (idx < 0) return false;
    if (idx != selectedIndex) {
        selectedIndex = idx;
        InvalidateVisual();
        if (onSelectionChanged) onSelectionChanged(selectedIndex);
    }
    return true;
}

bool DataGrid::OnRightClick(Point p) {
    const i32 idx = RowAtY(p.y);
    if (idx < 0) return false;
    if (onRowContextMenu) onRowContextMenu(idx);
    return true;
}

bool DataGrid::OnMouseWheel(Point, i32 delta) {
    const f32 maxScroll = MaxScroll();
    if (maxScroll <= 0.5f) return false;
    // delta 正 = 向上滚。一格 120，滚 3 行（和常见表格一致）。
    scrollOffset_ = std::clamp(scrollOffset_ - static_cast<f32>(delta) * rowHeight * 3.0f / 120.0f, 0.0f, maxScroll);
    InvalidateVisual();
    return true;
}

WP_TYPE_BEGIN(DataGrid, "DataGrid", Element)
    WP_PROP(ti, DataGrid, "columns", columnTitles, wp::Value::From(std::string()),
            wp::Prop_AffectsMeasure);
    WP_PROP(ti, DataGrid, "colWidths", columnWidths, wp::Value::From(std::string()),
            wp::Prop_AffectsMeasure);
    WP_PROP(ti, DataGrid, "rowHeight", rowHeight, wp::Value::From(26.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, DataGrid, "headerHeight", headerHeight, wp::Value::From(30.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, DataGrid, "selectedIndex", selectedIndex, wp::Value::From(i32{ -1 }), wp::Prop_AffectsRender);
    WP_PROP(ti, DataGrid, "fontSize", fontSize, wp::Value::From(12.5f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, DataGrid, "editable", editable, wp::Value::From(false), wp::Prop_None);
    WP_PROP_THEME(ti, DataGrid, "headerBackground", headerBackground, ThemeToken::ChipBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DataGrid, "headerForeground", headerForeground, ThemeToken::TextPrimary,
                 wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DataGrid, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DataGrid, "alternateBackground", alternateBackground, ThemeToken::CardBg,
                 wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DataGrid, "selectedBackground", selectedBackground, ThemeToken::SelectedBg,
                 wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DataGrid, "gridLine", gridLine, ThemeToken::CardBorder, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
