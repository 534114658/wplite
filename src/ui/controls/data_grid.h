// 数据表格：列定义 + 行数据 + 行选中 + 竖向滚动 + 可选单元格编辑。
//
// 定位：工业检测结果展示（实际项目里上百个只读列）+
// 配置表编辑（editable="true" 时双击单元格进编辑，对标 WPF DataGrid 的
// BeginEdit/CommitEdit/CancelEdit 语义）。
//
// 编辑态实现：内嵌 TextBox 子元素（挂 ownedChildren，由 DataGrid 手动定位），
// Enter 提交回写数据源、Esc 取消、失焦提交。不做点表头排序 / 列宽拖拽 / 虚拟化 ——
// 这些不是当前需求；真需要时从"数据源"入口接，不动渲染管线。
#pragma once

#include "meta/observable_list.h"
#include "ui/element.h"

#include <functional>
#include <string>
#include <vector>

namespace wp {

class TextBox;

class DataGrid : public Element, public CollectionListener {
public:
    struct Column {
        std::string title;
        f32 width = 0.0f;   // 0 = 自动（按剩余空间均分）；>0 = 固定像素
        bool stretch = false; // true = 吃掉剩余空间（colWidths 里写 "*"）
    };

    // 列定义：XML 写 columns="时间,结果,数值" + colWidths="140,*,90"（colWidths 可省，全省=均分）
    // 不直接挂 std::vector<Column> 属性：元对象的 Value 只支持标量，塞不进去。
    std::string columnTitles;
    std::string columnWidths;
    f32 rowHeight = 26.0f;
    f32 headerHeight = 30.0f;
    i32 selectedIndex = -1;
    f32 fontSize = 12.5f;
    // 单元格编辑总开关（XML: editable="true"）。关闭时双击只触发 onRowDoubleClick。
    bool editable = false;

    Color headerBackground = theme::Tok(ThemeToken::ChipBg);
    Color headerForeground = theme::Tok(ThemeToken::TextPrimary);
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    Color alternateBackground = theme::Tok(ThemeToken::CardBg);
    Color selectedBackground = theme::Tok(ThemeToken::SelectedBg);
    Color gridLine = theme::Tok(ThemeToken::CardBorder);
    Color emptyText = theme::Tok(ThemeToken::TextMuted);
    Color editBorder = theme::Tok(ThemeToken::Accent);

    // 行数据源。每项是一条用 '\t' 分隔的行（单元格里可能有逗号，所以不用逗号）。
    void SetItemsSource(ObservableList* src);

    std::function<void(i32)> onSelectionChanged;
    // 单元格提交后回调（row, col, 新文本）。数据源已回写，这里只做联动/打日志。
    std::function<void(i32, i32, const std::string&)> onCellEdited;
    // 双击行（无论 editable 与否）
    std::function<void(i32)> onRowDoubleClick;
    // 右键行（宿主自己在回调里挂 ContextMenu / ShowMenu）
    std::function<void(i32)> onRowContextMenu;

    // ---- 编辑态 ----
    bool IsEditing() const { return editingRow_ >= 0; }
    void CommitEdit();   // 提交当前编辑（Enter / 失焦路径）
    void CancelEdit();   // 取消（Esc）：编辑框销毁、数据源不变

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    bool OnMouseWheel(Point p, i32 delta) override;
    bool OnRightMouseDown(Point p) override;
    bool OnRightClick(Point p) override;
    WP_OBJECT_BODY(DataGrid)

    ~DataGrid() override;

    void OnCollectionChanged() override;
    void CopyRuntimeStateFrom(const Element* src) override;

    i32 RowCount() const;

protected:
    Size MeasureOverride(Size available) override;

private:
    void BeginEdit(i32 row, i32 col);
    void EndEdit(bool commit);
    void EnsureEditBox();
    Rect CellRect(i32 row, i32 col) const;      // 绝对坐标
    i32 ColAtX(f32 x) const;                    // 表头/行内 x → 列索引
    void WriteCell(i32 row, i32 col, const std::string& value);

    std::vector<std::string> RowAt(i32 index) const;
    Rect HeaderRect() const;
    Rect BodyRect() const;
    Rect RowRect(i32 index) const;
    f32 ColX(i32 col) const;
    f32 ColW(i32 col) const;
    f32 MaxScroll() const;
    i32 RowAtY(f32 y) const;

    void EnsureColumns() const;

    ObservableList* source_ = nullptr;
    f32 scrollOffset_ = 0.0f;
    // 从 columnTitles/columnWidths 解析出来的结果，惰性构建
    mutable std::vector<Column> cols_;
    mutable std::string colsFrom_;

    // ---- 编辑态 ----
    TextBox* editBox_ = nullptr;  // 惰性创建，ownedChildren 持有所有权；编辑间复用
    i32 editingRow_ = -1;
    i32 editingCol_ = -1;
    // 双击检测（同行同列 400ms 内两次按下 = 双击）
    long long lastDownMs_ = 0;
    i32 lastDownRow_ = -1;
    i32 lastDownCol_ = -1;
};

}  // namespace wp
