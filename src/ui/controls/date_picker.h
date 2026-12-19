// 日期选择器：文本框外观 + 点击弹出日历浮层（对齐 WPF DatePicker 的核心语义）。
//
// 用法（XML）：
//   <DatePicker id="dpStart" value="2026-12-13"/>
// 代码：
//   dp->onDateChanged = [](const std::string& d) { ... };   // d 形如 "2026-12-13"
//
// 浮层走 root->topLayer（和 ContextMenu 同一套机制）：
//   - 点日期 → 回填 value + onDateChanged + 关闭
//   - 点浮层外 → 宿主 DismissTopLayers 自动关闭
//   - ← / → 换月，‹ › 按钮换月，今天有描边、选中有填充
//
// 不做（相对 WPF 的简化，都有明确理由）：日期区间选择（CalendarSelectionMode）、
// 黑名单日期、文化差异的第一天（默认周日）、可编辑文本（只读 + 选择器）。
#pragma once

#include "ui/element.h"

#include <functional>
#include <string>

namespace wp {

class DatePicker : public Element {
public:
    std::string value;      // "YYYY-MM-DD"，空 = 未选择
    std::string caption;    // 左侧标签（可省）
    std::string placeholder = "选择日期";
    f32 fontSize = 13.0f;

    Color background = theme::Tok(ThemeToken::ChipBg);
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    Color borderColor = theme::Tok(ThemeToken::CardBorder);
    Color accentColor = theme::Tok(ThemeToken::Accent);
    Color mutedColor = theme::Tok(ThemeToken::TextMuted);
    Color popupBackground = theme::Tok(ThemeToken::PopoverBg);
    Color popupBorder = theme::Tok(ThemeToken::CardBorder);
    Color todayRing = theme::Tok(ThemeToken::Accent);

    std::function<void(const std::string&)> onDateChanged;

    void OpenCalendar();
    void CloseCalendar();
    bool IsCalendarOpen() const { return open_; }

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;

    // topLayer 浮层协议（与 ContextMenu 相同）
    void RenderTopLayer(Painter& p) override;
    bool HitTestTopLayer(Point p) const override;
    void OnMouseMove(Point p, bool dragging) override;
    void DismissTopLayer() override;

    WP_OBJECT_BODY(DatePicker)

protected:
    Size MeasureOverride(Size available) override;

private:
    struct Date {
        i32 y = 1970;
        i32 m = 1;   // 1..12
        i32 d = 1;
    };
    static bool ParseDate(const std::string& s, i32& y, i32& m, i32& d);
    static std::string FormatDate(i32 y, i32 m, i32 d);
    static Date Today();
    static i32 DaysInMonth(i32 y, i32 m);
    static i32 WeekdayOfFirst(i32 y, i32 m);  // 0=周日
    static void SplitDate(const std::string& s, i32& y, i32& m, i32& d, bool& valid);

    Rect CalendarRect() const;      // 浮层矩形（绝对坐标）
    Rect TextBoxRect() const;       // 本体文本区
    // 日历内部几何
    Rect TitleRowRect() const;
    Rect PrevBtnRect() const;
    Rect NextBtnRect() const;
    Rect GridCellRect(i32 row, i32 col) const;  // row: 0..5, col: 0..6
    // 命中：返回 -1 = 无；0..41 = 日期格（row*7+col）；-2 = ←；-3 = →；-4 = 标题
    i32 HitCalendar(Point p) const;

    void SetDate(i32 y, i32 m, i32 d);
    void ShiftMonth(i32 delta);

    bool open_ = false;
    Element* ownerRoot_ = nullptr;
    // 关闭时刻（毫秒）。window 在"点外部"时先 DismissTopLayers 再继续派发同一个点击，
    // 落回自己身上就是刚关完又被重开——150ms 内拦住。
    long long dismissedAtMs_ = 0;
    i32 viewYear_ = 0;
    i32 viewMonth_ = 0;
    i32 hoverCell_ = -1;
};

}  // namespace wp
