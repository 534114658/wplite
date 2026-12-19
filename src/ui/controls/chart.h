// 仪表盘控件族：折线图 / 柱状图 / 环形仪表 / 数值卡片 / 状态灯 / 进度环。
//
// 数据源约定（和 DataGrid 完全一致，不另开一套）：
//   每项是一段文字，`\t` 分隔字段。
//   图表认识两种形式：
//     "12.5"            → 只有数值
//     "曝光\t12.5"       → 标签 + 数值（标签用于 X 轴/柱下标注）
//   数值解析失败（空串、非数字）按 0 处理并记一条日志 —— 图表不能因为一个坏数据整块不画。
//
// 为什么不做成"每项一个对象"（像 WPF 的 ItemsSource 绑定复杂对象）：
// 那需要 Value 支持"列表的元素是对象"，等于把类型擦除再推一层。
// 当前所有图表的数据都是"标签 + 一个数"，字符串足够，解析成本可忽略。
#pragma once

#include "meta/observable_list.h"
#include "ui/element.h"

#include <string>
#include <vector>

namespace wp {

// ---------------------------------------------------------------------------
// 共用数据解析（所有图表控件都走这里，保证行为一致）
// ---------------------------------------------------------------------------
struct ChartDatum {
    std::string label;
    f32 value = 0.0f;
};

// 把 ObservableList 解成数值序列。空列表返回空 vector。
std::vector<ChartDatum> ParseChartData(const ObservableList& list);

// 数据里的最小/最大值（两端各留 = 空列表时返回 {0,1}，避免除零）
struct ChartRange {
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    bool valid() const { return hi > lo; }
};
ChartRange ComputeRange(const std::vector<ChartDatum>& data, bool includeZero = true);

// ---------------------------------------------------------------------------
// 折线图
// ---------------------------------------------------------------------------
class LineChart : public Element, public CollectionListener {
public:
    std::string caption;
    std::vector<ChartDatum> series;   // 直接赋值也行；SetItemsSource 时会自动同步
    Color lineColor = theme::Tok(ThemeToken::Accent);
    Color gridColor = theme::Tok(ThemeToken::Divider);
    Color textColor = theme::Tok(ThemeToken::TextSecondary);
    // 是否填充折线下方区域（面积图）
    bool area = false;
    f32 lineWidth = 2.0f;
    bool showGrid = true;
    // SPC 参考线（控制图的 UCL/LCL/均值线等）：逗号分隔的 y 值，如 "8.2,7.5,6.8"。
    // referenceLabels 可省（"UCL,均值,LCL"），画在参考线右端；值超出数据范围会扩展 Y 轴。
    std::string referenceLines;
    std::string referenceLabels;
    Color referenceColor = theme::Tok(ThemeToken::Warning);

    void SetItemsSource(ObservableList* src);
    void OnCollectionChanged() override;

    void Render(Painter& p) override;

    WP_OBJECT_BODY(LineChart)

protected:
    Size MeasureOverride(Size available) override;

private:
    ObservableList* src_ = nullptr;
};

// ---------------------------------------------------------------------------
// 柱状图
// ---------------------------------------------------------------------------
class BarChart : public Element, public CollectionListener {
public:
    std::string caption;
    std::vector<ChartDatum> series;
    Color barColor = theme::Tok(ThemeToken::Accent);
    Color gridColor = theme::Tok(ThemeToken::Divider);
    Color textColor = theme::Tok(ThemeToken::TextSecondary);
    f32 barGap = 4.0f;     // 柱间距
    f32 cornerRadius = 2.0f;
    bool showValues = false;  // 柱顶显示数值

    void SetItemsSource(ObservableList* src);
    void OnCollectionChanged() override;

    void Render(Painter& p) override;

    WP_OBJECT_BODY(BarChart)

protected:
    Size MeasureOverride(Size available) override;

private:
    ObservableList* src_ = nullptr;
};

// ---------------------------------------------------------------------------
// 环形仪表（半圆或整圈扇形进度 + 中心读数）
// ---------------------------------------------------------------------------
class Gauge : public Element {
public:
    std::string caption;
    std::string unit;
    f32 minimum = 0.0f;
    f32 maximum = 100.0f;
    f32 value = 0.0f;
    i32 decimals = 0;
    // 整圈起始角与跨度（度）。默认 -90 起 360 跨度 = 整圈；
    // 做半圆仪表改成 startAngle=-180, spanAngle=180。
    f32 startAngle = -90.0f;
    f32 spanAngle = 270.0f;  // 270° 的表盘是仪表盘的常见形态（上方留口）

    Color trackColor = theme::Tok(ThemeToken::Track);
    Color fillColor = theme::Tok(ThemeToken::Accent);
    Color textColor = theme::Tok(ThemeToken::TextPrimary);
    Color captionColor = theme::Tok(ThemeToken::TextSecondary);
    f32 ringWidth = 10.0f;

    void Render(Painter& p) override;

    WP_OBJECT_BODY(Gauge)

protected:
    Size MeasureOverride(Size available) override;
};

// ---------------------------------------------------------------------------
// 数值卡片：标题 + 大数字 + 单位 + 副标题
// ---------------------------------------------------------------------------
class StatCard : public Element {
public:
    std::string caption;
    std::string value;      // 用字符串而不是 f32：卡片常显示"12.5 ms"、"3/8"这种混合内容
    std::string unit;
    std::string hint;       // 底部小字（趋势/说明）

    Color background = theme::Tok(ThemeToken::CardBg);
    Color borderColor = theme::Tok(ThemeToken::CardBorder);
    Color captionColor = theme::Tok(ThemeToken::TextSecondary);
    Color valueColor = theme::Tok(ThemeToken::TextPrimary);
    Color hintColor = theme::Tok(ThemeToken::TextMuted);
    f32 cornerRadius = 8.0f;
    // 卡片投影（Fluent 风格）。默认关：老界面观感不变，需要的界面显式开。
    bool shadow = false;
    f32 shadowBlur = 10.0f;
    f32 shadowOffsetY = 3.0f;

    void Render(Painter& p) override;

    WP_OBJECT_BODY(StatCard)

protected:
    Size MeasureOverride(Size available) override;
};

// ---------------------------------------------------------------------------
// 状态灯：一个小圆点 + 文字
// ---------------------------------------------------------------------------
class StatusLight : public Element {
public:
    std::string text;
    // ok / warn / error / idle —— 决定圆点颜色
    std::string status = "idle";
    f32 dotRadius = 4.5f;

    Color textColor = theme::Tok(ThemeToken::TextSecondary);

    void Render(Painter& p) override;

    WP_OBJECT_BODY(StatusLight)

protected:
    Size MeasureOverride(Size available) override;
};

// ---------------------------------------------------------------------------
// 进度环：圆环 + 中心百分比
// ---------------------------------------------------------------------------
class ProgressRing : public Element {
public:
    f32 value = 0.0f;  // 0~1
    f32 ringWidth = 8.0f;
    bool showPercent = true;

    Color trackColor = theme::Tok(ThemeToken::Track);
    Color fillColor = theme::Tok(ThemeToken::Accent);
    Color textColor = theme::Tok(ThemeToken::TextPrimary);

    void Render(Painter& p) override;

    WP_OBJECT_BODY(ProgressRing)

protected:
    Size MeasureOverride(Size available) override;
};

// 注册所有图表控件（RegisterBuiltinTypes 里调用）
void RegisterChartTypes();

}  // namespace wp
