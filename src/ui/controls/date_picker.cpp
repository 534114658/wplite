#include "ui/controls/date_picker.h"

#include "core/base.h"
#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace wp {

namespace {
using std::chrono::day;
using std::chrono::days;
using std::chrono::floor;
using std::chrono::month;
using std::chrono::sys_days;
using std::chrono::system_clock;
using std::chrono::weekday;
using std::chrono::year;
using std::chrono::year_month_day;
using std::chrono::months;

constexpr f32 kPadH = 10.0f;
constexpr f32 kCellW = 32.0f;
constexpr f32 kCellH = 28.0f;
constexpr f32 kHeaderH = 16.0f;   // 星期行
constexpr f32 kTitleH = 30.0f;    // 月份标题行
constexpr f32 kPopupPad = 8.0f;
constexpr f32 kDefaultW = 150.0f;
constexpr f32 kDefaultH = 30.0f;
// "同一次点击"守卫窗口：window 在点击外部时先 DismissTopLayers 再继续派发同一个
// WM_LBUTTONDOWN，如果不拦一下，点自己会"关掉又立刻重新打开"。ComboBox 同款问题一起修。
constexpr long long kDismissGuardMs = 150;
constexpr const char* kWhWeekday = "日一二三四五六";

// year_month_day 的 month/day 是 unsigned，i32 直接初始化会报收缩转换——统一走这里
inline year_month_day MakeYmd(i32 y, i32 m, i32 d) {
    return year_month_day{year{y}, month{static_cast<unsigned>(m)}, day{static_cast<unsigned>(d)}};
}

long long NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               system_clock::now().time_since_epoch())
        .count();
}
} // namespace

bool DatePicker::ParseDate(const std::string& s, i32& y, i32& m, i32& d) {
    i32 a = 0, b = 0, c = 0;
    if (std::sscanf(s.c_str(), "%d-%d-%d", &a, &b, &c) != 3) return false;
    if (!MakeYmd(a, b, c).ok()) return false;
    y = a;
    m = b;
    d = c;
    return true;
}

std::string DatePicker::FormatDate(i32 y, i32 m, i32 d) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
    return buf;
}

DatePicker::Date DatePicker::Today() {
    const year_month_day ymd{floor<days>(system_clock::now())};
    return Date{static_cast<i32>(ymd.year()), static_cast<i32>(static_cast<unsigned>(ymd.month())),
                static_cast<i32>(static_cast<unsigned>(ymd.day()))};
}

i32 DatePicker::DaysInMonth(i32 y, i32 m) {
    // 手算而不是 chrono 的"下月一号减一天"：月份天数就是一张表 + 闰年规则，
    // 绕 chrono 反而要处理 explicit 构造，没有收益。
    static const i32 kDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) return 30;
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return kDays[m - 1];
}

i32 DatePicker::WeekdayOfFirst(i32 y, i32 m) {
    const weekday wd{sys_days{MakeYmd(y, m, 1)}};
    return static_cast<i32>(wd.c_encoding());  // 0=周日
}

void DatePicker::SplitDate(const std::string& s, i32& y, i32& m, i32& d, bool& valid) {
    valid = ParseDate(s, y, m, d);
    if (!valid) {
        const Date t = Today();
        y = t.y;
        m = t.m;
        d = t.d;
    }
}

// ==================== 几何 ====================

Rect DatePicker::TextBoxRect() const {
    Rect r = absBounds;
    if (!caption.empty()) {
        // 标签占左侧固定 90，剩余是输入区（和 TextBox/Slider 的 caption 习惯一致）
        r.x += 90.0f;
        r.w = std::max(40.0f, r.w - 90.0f);
    }
    return r;
}

Rect DatePicker::CalendarRect() const {
    const f32 w = kCellW * 7.0f + kPopupPad * 2.0f;
    const f32 h = kTitleH + kHeaderH + kCellH * 6.0f + kPopupPad * 2.0f;
    const Rect base = TextBoxRect();
    f32 x = base.x;
    f32 y = base.y + base.h + 4.0f;
    // 贴着下方展开；碰到窗口底翻到上方
    if (ownerRoot_) {
        const Rect win = ownerRoot_->absBounds;
        if (y + h > win.y + win.h) y = std::max(win.y, base.y - h - 4.0f);
        if (x + w > win.x + win.w) x = std::max(win.x, win.x + win.w - w);
    }
    return Rect{ x, y, w, h };
}

Rect DatePicker::TitleRowRect() const {
    const Rect c = CalendarRect();
    return Rect{ c.x + kPopupPad, c.y + kPopupPad, c.w - kPopupPad * 2.0f, kTitleH };
}

Rect DatePicker::PrevBtnRect() const {
    const Rect t = TitleRowRect();
    return Rect{ t.x, t.y, 26.0f, t.h };
}

Rect DatePicker::NextBtnRect() const {
    const Rect t = TitleRowRect();
    return Rect{ t.x + t.w - 26.0f, t.y, 26.0f, t.h };
}

Rect DatePicker::GridCellRect(i32 row, i32 col) const {
    const Rect c = CalendarRect();
    return Rect{ c.x + kPopupPad + static_cast<f32>(col) * kCellW,
                 c.y + kPopupPad + kTitleH + kHeaderH + static_cast<f32>(row) * kCellH, kCellW, kCellH };
}

i32 DatePicker::HitCalendar(Point p) const {
    if (!open_ || !CalendarRect().Contains(p)) return -1;
    if (PrevBtnRect().Contains(p)) return -2;
    if (NextBtnRect().Contains(p)) return -3;
    if (TitleRowRect().Contains(p)) return -4;
    for (i32 row = 0; row < 6; ++row) {
        for (i32 col = 0; col < 7; ++col) {
            if (GridCellRect(row, col).Contains(p)) return row * 7 + col;
        }
    }
    return -4;  // 浮层内但不在任何格子（padding 边缘）：吞掉点击
}

// ==================== 状态 ====================

void DatePicker::OpenCalendar() {
    if (open_) return;
    i32 y, m, d;
    bool valid;
    SplitDate(value, y, m, d, valid);
    viewYear_ = y;
    viewMonth_ = m;
    if (!ownerRoot_) {
        for (Element* e = parent; e; e = e->parent) {
            if (e->GetTypeInfo().name == "Window") {
                ownerRoot_ = e;
                break;
            }
        }
    }
    if (!ownerRoot_) return;
    open_ = true;
    hoverCell_ = -1;
    ownerRoot_->topLayer.push_back(this);
    InvalidateVisual();
}

void DatePicker::CloseCalendar() {
    if (!open_) return;
    open_ = false;
    hoverCell_ = -1;
    dismissedAtMs_ = NowMs();
    if (ownerRoot_) {
        auto& layer = ownerRoot_->topLayer;
        layer.erase(std::remove(layer.begin(), layer.end(), this), layer.end());
    }
    InvalidateVisual();
}

void DatePicker::DismissTopLayer() { CloseCalendar(); }

void DatePicker::SetDate(i32 y, i32 m, i32 d) {
    value = FormatDate(y, m, d);
    if (onDateChanged) onDateChanged(value);
    InvalidateVisual();
}

void DatePicker::ShiftMonth(i32 delta) {
    i32 y = viewYear_;
    i32 m = viewMonth_ + delta;
    while (m > 12) { m -= 12; ++y; }
    while (m < 1) { m += 12; --y; }
    viewYear_ = y;
    viewMonth_ = m;
    InvalidateVisual();
}

// ==================== 绘制 ====================

Size DatePicker::MeasureOverride(Size available) {
    f32 w = available.w > 0.0f ? available.w : kDefaultW;
    if (!caption.empty()) w = std::max(w, 90.0f + kDefaultW);
    return Size{ w, kDefaultH };
}

void DatePicker::Render(Painter& p) {
    const Rect box = TextBoxRect();
    p.FillRoundRect(box, 6.0f, background);
    p.StrokeRoundRect(box, 6.0f, borderColor, 1.0f);

    if (!caption.empty()) {
        if (auto cap = ui::MakeText(caption, 13.0f, false, 0.0f)) {
            p.DrawText(*cap, Rect{ absBounds.x, absBounds.y, 86.0f, absBounds.h }, foreground, HAlign::Left,
                       VAlign::Middle);
        }
    }

    const bool hasValue = !value.empty();
    if (auto t = ui::MakeText(hasValue ? value : placeholder, fontSize, false, 0.0f)) {
        p.DrawText(*t, Rect{ box.x + kPadH, box.y, box.w - kPadH * 2.0f - 18.0f, box.h },
                   hasValue ? foreground : mutedColor, HAlign::Left, VAlign::Middle);
    }

    // 右侧日历小图标：一个方框 + 顶部两条装订线 + 一行标题线（不引图标资源）
    const f32 iconW = 14.0f;
    const f32 iconH = 13.0f;
    const Rect icon{ box.x + box.w - kPadH - iconW, box.y + (box.h - iconH) * 0.5f, iconW, iconH };
    p.StrokeRoundRect(icon, 2.0f, mutedColor, 1.2f);
    p.StrokeLine(Point{ icon.x, icon.y + 4.0f }, Point{ icon.x + icon.w, icon.y + 4.0f }, mutedColor, 1.0f);
    p.StrokeLine(Point{ icon.x + 3.5f, icon.y - 1.5f }, Point{ icon.x + 3.5f, icon.y + 2.0f }, mutedColor, 1.2f);
    p.StrokeLine(Point{ icon.x + icon.w - 3.5f, icon.y - 1.5f },
                 Point{ icon.x + icon.w - 3.5f, icon.y + 2.0f }, mutedColor, 1.2f);
}

void DatePicker::RenderTopLayer(Painter& p) {
    if (!open_) return;
    const Rect c = CalendarRect();
    p.FillRoundRect(c, 8.0f, popupBackground);
    p.StrokeRoundRect(c, 8.0f, popupBorder, 1.0f);

    const Rect title = TitleRowRect();
    char titleBuf[32];
    std::snprintf(titleBuf, sizeof(titleBuf), "%d 年 %d 月", viewYear_, viewMonth_);
    if (auto t = ui::MakeText(titleBuf, 12.5f, true, 0.0f)) {
        p.DrawText(*t, title, foreground, HAlign::Center, VAlign::Middle);
    }

    // ‹ › 换月按钮（用两条斜线画箭头，免图标资源）
    for (i32 dir = -1; dir <= 1; dir += 2) {
        const Rect b = dir < 0 ? PrevBtnRect() : NextBtnRect();
        const f32 cx = b.x + b.w * 0.5f;
        const f32 cy = b.y + b.h * 0.5f;
        const f32 s = 4.0f;
        if (dir < 0) {
            p.StrokeLine(Point{ cx + s * 0.5f, cy - s }, Point{ cx - s * 0.5f, cy }, mutedColor, 1.6f);
            p.StrokeLine(Point{ cx - s * 0.5f, cy }, Point{ cx + s * 0.5f, cy + s }, mutedColor, 1.6f);
        } else {
            p.StrokeLine(Point{ cx - s * 0.5f, cy - s }, Point{ cx + s * 0.5f, cy }, mutedColor, 1.6f);
            p.StrokeLine(Point{ cx + s * 0.5f, cy }, Point{ cx - s * 0.5f, cy + s }, mutedColor, 1.6f);
        }
    }

    // 星期行
    const Rect c0 = CalendarRect();
    for (i32 col = 0; col < 7; ++col) {
        const Rect cell = GridCellRect(0, col);
        static const char* const wk[7] = { "日", "一", "二", "三", "四", "五", "六" };
        if (auto t = ui::MakeText(wk[col], 10.5f, false, 0.0f)) {
            p.DrawText(*t, Rect{ cell.x, c0.y + kPopupPad + kTitleH, cell.w, kHeaderH }, mutedColor,
                       HAlign::Center, VAlign::Middle);
        }
    }

    // 日期网格
    i32 sy, sm, sd;
    bool hasValue;
    SplitDate(value, sy, sm, sd, hasValue);
    const Date today = Today();
    const i32 firstWeekday = WeekdayOfFirst(viewYear_, viewMonth_);
    const i32 days = DaysInMonth(viewYear_, viewMonth_);
    for (i32 row = 0; row < 6; ++row) {
        for (i32 col = 0; col < 7; ++col) {
            const i32 cellIndex = row * 7 + col;
            const i32 dayNum = cellIndex - firstWeekday + 1;
            if (dayNum < 1 || dayNum > days) continue;
            const Rect cell = GridCellRect(row, col);
            const bool isSel = hasValue && sy == viewYear_ && sm == viewMonth_ && sd == dayNum;
            const bool isToday = today.y == viewYear_ && today.m == viewMonth_ && today.d == dayNum;
            const bool isHover = hoverCell_ == cellIndex;
            if (isSel) {
                p.FillRoundRect(Rect{ cell.x + 2.0f, cell.y + 1.0f, cell.w - 4.0f, cell.h - 2.0f }, 5.0f,
                                accentColor);
            } else if (isHover) {
                p.FillRoundRect(Rect{ cell.x + 2.0f, cell.y + 1.0f, cell.w - 4.0f, cell.h - 2.0f }, 5.0f,
                                theme::Tok(ThemeToken::HoverBg));
            } else if (isToday) {
                p.StrokeRoundRect(Rect{ cell.x + 2.5f, cell.y + 1.5f, cell.w - 5.0f, cell.h - 3.0f }, 5.0f,
                                  todayRing, 1.2f);
            }
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%d", dayNum);
            const Color fg = isSel ? theme::Tok(ThemeToken::AccentText) : foreground;
            if (auto t = ui::MakeText(buf, 11.5f, isSel, 0.0f)) {
                p.DrawText(*t, cell, fg, HAlign::Center, VAlign::Middle);
            }
        }
    }
}

bool DatePicker::HitTestTopLayer(Point p) const { return open_ && CalendarRect().Contains(p); }

void DatePicker::OnMouseMove(Point p, bool) {
    if (!open_) return;
    const i32 cell = HitCalendar(p);
    const i32 hover = cell >= 0 ? cell : -1;
    if (hover != hoverCell_) {
        hoverCell_ = hover;
        InvalidateVisual();
    }
}

// ==================== 交互 ====================

bool DatePicker::OnMouseDown(Point p) {
    if (open_) {
        // 浮层内的点击先走这里（window 在命中 topLayer 时直接调 OnMouseDown）
        const i32 cell = HitCalendar(p);
        if (cell == -2) {
            ShiftMonth(-1);
            return true;
        }
        if (cell == -3) {
            ShiftMonth(1);
            return true;
        }
        if (cell >= 0) {
            const i32 firstWeekday = WeekdayOfFirst(viewYear_, viewMonth_);
            const i32 dayNum = cell - firstWeekday + 1;
            if (dayNum >= 1 && dayNum <= DaysInMonth(viewYear_, viewMonth_)) {
                const i32 y = viewYear_;
                const i32 m = viewMonth_;
                CloseCalendar();
                SetDate(y, m, dayNum);
            }
            return true;
        }
        CloseCalendar();  // 浮层内空白（padding/标题区）→ 关掉
        return true;
    }

    if (!absBounds.Contains(p)) return false;
    // 同一次点击的守卫：window 点外部时先 DismissTopLayers 再继续派发，
    // 落到自己身上就是刚关完又被重新打开。150ms 内不重开。
    if (dismissedAtMs_ != 0 && NowMs() - dismissedAtMs_ < kDismissGuardMs) return true;
    OpenCalendar();
    return true;
}

WP_TYPE_BEGIN(DatePicker, "DatePicker", Element)
    WP_PROP(ti, DatePicker, "value", value, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, DatePicker, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, DatePicker, "placeholder", placeholder, wp::Value::From(std::string("选择日期")),
            wp::Prop_AffectsRender);
    WP_PROP(ti, DatePicker, "fontSize", fontSize, wp::Value::From(13.0f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, DatePicker, "background", background, ThemeToken::ChipBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DatePicker, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DatePicker, "borderColor", borderColor, ThemeToken::CardBorder, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DatePicker, "accentColor", accentColor, ThemeToken::Accent, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DatePicker, "mutedColor", mutedColor, ThemeToken::TextMuted, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DatePicker, "popupBackground", popupBackground, ThemeToken::PopoverBg,
                  wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DatePicker, "popupBorder", popupBorder, ThemeToken::CardBorder, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, DatePicker, "todayRing", todayRing, ThemeToken::Accent, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
