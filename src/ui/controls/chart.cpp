#include "ui/controls/chart.h"

#include "core/base.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace wp {

namespace {

// 从 "标签\t数值" 或 "数值" 里拆出两段
void SplitDatum(const std::string& raw, ChartDatum& out) {
    const size_t tab = raw.find('\t');
    if (tab == std::string::npos) {
        out.label.clear();
        out.value = std::strtof(raw.c_str(), nullptr);
        return;
    }
    out.label = raw.substr(0, tab);
    out.value = std::strtof(raw.c_str() + tab + 1, nullptr);
}

}  // namespace

std::vector<ChartDatum> ParseChartData(const ObservableList& list) {
    std::vector<ChartDatum> out;
    out.reserve(list.Count());
    for (const auto& s : list.Items()) {
        ChartDatum d;
        SplitDatum(s, d);
        out.push_back(std::move(d));
    }
    return out;
}

ChartRange ComputeRange(const std::vector<ChartDatum>& data, bool includeZero) {
    ChartRange r;
    if (data.empty()) return r;
    f32 lo = data[0].value;
    f32 hi = data[0].value;
    for (const auto& d : data) {
        lo = std::min(lo, d.value);
        hi = std::max(hi, d.value);
    }
    if (includeZero) {
        // 从 0 起画：否则"全是 97~100 的曲线"会被放大成剧烈起伏，读起来完全误导。
        lo = std::min(lo, 0.0f);
    }
    if (hi - lo < 1.0e-4f) hi = lo + 1.0f;
    r.lo = lo;
    r.hi = hi;
    return r;
}

// ===========================================================================
// LineChart
// ===========================================================================

void LineChart::SetItemsSource(ObservableList* src) {
    if (src_ == src) return;
    if (src_) src_->Unsubscribe(this);
    src_ = src;
    if (src_) src_->Subscribe(this);
    OnCollectionChanged();
}

void LineChart::OnCollectionChanged() {
    if (src_) series = ParseChartData(*src_);
    InvalidateMeasure();
    InvalidateVisual();
}

Size LineChart::MeasureOverride(Size available) {
    const f32 w = available.w > 0.0f ? available.w : 240.0f;
    return Size{ w, 160.0f };
}

void LineChart::Render(Painter& p) {
    const Rect b = absBounds;
    constexpr f32 kPadL = 44.0f;   // 左侧留给 Y 轴刻度
    constexpr f32 kPadR = 10.0f;
    constexpr f32 kPadT = 22.0f;   // 顶部留给标题
    constexpr f32 kPadB = 22.0f;   // 底部留给 X 轴标签

    if (!caption.empty()) {
        if (auto cap = ui::MakeText(caption, 12.0f, false, 0.0f)) {
            p.DrawText(*cap, Rect{ b.x, b.y, b.w, 18.0f }, textColor, HAlign::Left, VAlign::Middle);
        }
    }

    const Rect plot{ b.x + kPadL, b.y + kPadT, std::max(10.0f, b.w - kPadL - kPadR),
                     std::max(10.0f, b.h - kPadT - kPadB) };
    // SPC 参考线（UCL/LCL/均值线）：逗号分隔的 y 值 + 可省标签。
    // 参考线可能落在数据范围外（UCL 常在上方），先扩展 Y 范围再画，否则会被画到框外。
    struct RefLine { f32 value; std::string label; };
    std::vector<RefLine> refs;
    {
        const std::vector<std::string> vals = ui::SplitList(referenceLines);
        const std::vector<std::string> labels = ui::SplitList(referenceLabels);
        for (size_t i = 0; i < vals.size(); ++i) {
            if (vals[i].empty()) continue;
            RefLine rl;
            rl.value = static_cast<f32>(std::atof(vals[i].c_str()));
            if (i < labels.size()) rl.label = labels[i];
            refs.push_back(std::move(rl));
        }
    }

    ChartRange r = ComputeRange(series);
    for (const auto& rl : refs) {
        r.lo = std::min(r.lo, rl.value);
        r.hi = std::max(r.hi, rl.value);
    }
    if (r.hi - r.lo < 1e-6f) r.hi = r.lo + 1.0f;  // 全是同一个值时撑开一点，别除零
    auto yOf = [&](f32 v) { return plot.y + plot.h - (v - r.lo) / (r.hi - r.lo) * plot.h; };

    // 网格 + Y 轴刻度（4 条横线）
    if (showGrid) {
        for (int i = 0; i <= 4; ++i) {
            const f32 t = static_cast<f32>(i) / 4.0f;
            const f32 y = plot.y + plot.h * t;
            p.StrokeLine(Point{ plot.x, y }, Point{ plot.x + plot.w, y }, gridColor, 1.0f);
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.0f", static_cast<double>(r.hi - (r.hi - r.lo) * t));
            if (auto lbl = ui::MakeText(buf, 10.0f, false, 0.0f)) {
                p.DrawText(*lbl, Rect{ b.x, y - 8.0f, kPadL - 6.0f, 16.0f }, textColor, HAlign::Right,
                           VAlign::Middle);
            }
        }
    }

    // 参考线：分段短线模拟虚线（Painter 无虚线原语；6/4 节奏视觉足够）。
    // 画在网格之后、折线之前——数据线压住参考线（数据比阈值重要）。
    for (const auto& rl : refs) {
        const f32 y = yOf(rl.value);
        constexpr f32 kSeg = 6.0f, kGap = 4.0f;
        for (f32 x = plot.x; x < plot.x + plot.w; x += kSeg + kGap) {
            p.StrokeLine(Point{ x, y }, Point{ std::min(x + kSeg, plot.x + plot.w), y }, referenceColor, 1.2f);
        }
        if (!rl.label.empty()) {
            if (auto lbl = ui::MakeText(rl.label, 9.5f, true, 0.0f)) {
                p.DrawText(*lbl, Rect{ plot.x + plot.w - 64.0f, y - 8.0f, 62.0f, 16.0f }, referenceColor,
                           HAlign::Right, VAlign::Middle);
            }
        }
    }

    if (series.empty()) return;

    // 顶点：单点时居中画，多点均匀分布
    std::vector<Point> pts;
    pts.reserve(series.size());
    const f32 step = series.size() > 1 ? plot.w / static_cast<f32>(series.size() - 1) : 0.0f;
    for (size_t i = 0; i < series.size(); ++i) {
        const f32 x = series.size() > 1 ? plot.x + step * static_cast<f32>(i) : plot.x + plot.w * 0.5f;
        pts.push_back(Point{ x, yOf(series[i].value) });
    }

    // 面积：把首尾拉到基线（plot 底边）形成一个闭合多边形
    if (area && !pts.empty()) {
        std::vector<Point> poly = pts;
        poly.push_back(Point{ pts.back().x, plot.y + plot.h });
        poly.push_back(Point{ pts.front().x, plot.y + plot.h });
        p.FillPolygon(poly, lineColor.WithAlpha(0.18f));
    }

    p.DrawPolyline(pts, lineColor, lineWidth, false);

    // 顶点圆点：点少的时候画，多了就不画（糊成一片反而看不清趋势）
    if (pts.size() <= 40) {
        for (const auto& pt : pts) p.FillCircle(pt, 2.5f, lineColor);
    }

    // X 轴标签：只画首、中、尾三个，全画必然重叠
    auto drawXLabel = [&](size_t i) {
        if (i >= series.size() || series[i].label.empty()) return;
        const f32 x = series.size() > 1 ? plot.x + step * static_cast<f32>(i) : plot.x + plot.w * 0.5f;
        if (auto lbl = ui::MakeText(series[i].label, 10.0f, false, 0.0f)) {
            p.DrawText(*lbl, Rect{ x - 40.0f, plot.y + plot.h + 2.0f, 80.0f, 16.0f }, textColor, HAlign::Center,
                       VAlign::Middle);
        }
    };
    drawXLabel(0);
    if (series.size() > 2) drawXLabel(series.size() / 2);
    drawXLabel(series.size() - 1);
}

// ===========================================================================
// BarChart
// ===========================================================================

void BarChart::SetItemsSource(ObservableList* src) {
    if (src_ == src) return;
    if (src_) src_->Unsubscribe(this);
    src_ = src;
    if (src_) src_->Subscribe(this);
    OnCollectionChanged();
}

void BarChart::OnCollectionChanged() {
    if (src_) series = ParseChartData(*src_);
    InvalidateMeasure();
    InvalidateVisual();
}

Size BarChart::MeasureOverride(Size available) {
    const f32 w = available.w > 0.0f ? available.w : 240.0f;
    return Size{ w, 150.0f };
}

void BarChart::Render(Painter& p) {
    const Rect b = absBounds;
    constexpr f32 kPadL = 40.0f;
    constexpr f32 kPadR = 8.0f;
    constexpr f32 kPadT = 22.0f;
    constexpr f32 kPadB = 20.0f;

    if (!caption.empty()) {
        if (auto cap = ui::MakeText(caption, 12.0f, false, 0.0f)) {
            p.DrawText(*cap, Rect{ b.x, b.y, b.w, 18.0f }, textColor, HAlign::Left, VAlign::Middle);
        }
    }

    const Rect plot{ b.x + kPadL, b.y + kPadT, std::max(10.0f, b.w - kPadL - kPadR),
                     std::max(10.0f, b.h - kPadT - kPadB) };
    // 给顶部留 8% headroom：showValues 时数值标签画在柱顶上方 15px，
    // 若最高柱正好顶到 plot 上沿，标签就溢出到标题区、被裁掉（实测过：首柱的"62"悬在空中看不见）。
    // 空出这一档比"标签画进柱子里"可靠 —— 柱子矮的时候画进去反而叠字。
    const ChartRange raw = ComputeRange(series);
    ChartRange r = raw;
    r.hi = raw.hi + (raw.hi - raw.lo) * 0.08f;

    // 基线
    p.StrokeLine(Point{ plot.x, plot.y + plot.h }, Point{ plot.x + plot.w, plot.y + plot.h }, gridColor, 1.0f);
    if (series.empty()) return;

    const f32 slot = plot.w / static_cast<f32>(series.size());
    const f32 barW = std::max(2.0f, slot - barGap);
    for (size_t i = 0; i < series.size(); ++i) {
        const f32 v = series[i].value;
        const f32 h = (v - r.lo) / (r.hi - r.lo) * plot.h;
        const f32 x = plot.x + slot * static_cast<f32>(i) + barGap * 0.5f;
        const Rect bar{ x, plot.y + plot.h - h, barW, h };
        if (h > 0.5f) p.FillRoundRect(bar, cornerRadius, barColor);

        if (showValues) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.0f", static_cast<double>(v));
            if (auto lbl = ui::MakeText(buf, 10.0f, false, 0.0f)) {
                p.DrawText(*lbl, Rect{ x - 6.0f, bar.y - 15.0f, barW + 12.0f, 14.0f }, textColor, HAlign::Center,
                           VAlign::Middle);
            }
        }
        if (!series[i].label.empty()) {
            if (auto lbl = ui::MakeText(series[i].label, 10.0f, false, 0.0f)) {
                p.DrawText(*lbl, Rect{ x - 10.0f, plot.y + plot.h + 1.0f, barW + 20.0f, 16.0f }, textColor,
                           HAlign::Center, VAlign::Middle);
            }
        }
    }
}

// ===========================================================================
// Gauge（环形仪表）
// ===========================================================================

Size Gauge::MeasureOverride(Size available) {
    (void)available;
    return Size{ 160.0f, 160.0f };  // 方形，中心画圆
}

void Gauge::Render(Painter& p) {
    const Rect b = absBounds;
    const f32 radius = std::min(b.w, b.h) * 0.5f - ringWidth * 0.5f - 2.0f;
    if (radius <= 2.0f) return;
    const Point center{ b.x + b.w * 0.5f, b.y + b.h * 0.5f };

    // 复用 StrokeAnnulus：这就是"不为图表另开几何原语"的具体体现
    p.StrokeAnnulus(center, radius, radius, startAngle, spanAngle, trackColor, ringWidth);

    const f32 span = maximum - minimum;
    const f32 k = span > 1.0e-6f ? Clamp01((value - minimum) / span) : 0.0f;
    if (k > 0.001f) {
        p.StrokeAnnulus(center, radius, radius, startAngle, spanAngle * k, fillColor, ringWidth);
    }

    // 中心读数
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", static_cast<int>(decimals), static_cast<double>(value));
    std::string vs = buf;
    if (!unit.empty()) vs += " " + unit;
    if (auto v = ui::MakeText(vs, 22.0f, true, 0.0f)) {
        const f32 vh = v->GetSize().h;
        p.DrawText(*v, Rect{ b.x, center.y - vh * 0.9f, b.w, vh }, textColor, HAlign::Center, VAlign::Middle);
    }
    if (!caption.empty()) {
        if (auto c = ui::MakeText(caption, 11.0f, false, 0.0f)) {
            p.DrawText(*c, Rect{ b.x, center.y + 10.0f, b.w, 16.0f }, captionColor, HAlign::Center, VAlign::Middle);
        }
    }
}

// ===========================================================================
// StatCard
// ===========================================================================

Size StatCard::MeasureOverride(Size available) {
    const f32 w = available.w > 0.0f ? available.w : 180.0f;
    return Size{ w, 86.0f };
}

void StatCard::Render(Painter& p) {
    const Rect b = absBounds;
    if (shadow) p.DrawShadow(b, cornerRadius, shadowBlur, shadowOffsetY, Color{ 0.0f, 0.0f, 0.0f, 0.14f });
    p.FillRoundRect(b, cornerRadius, background);
    p.StrokeRoundRect(b, cornerRadius, borderColor, 1.0f);

    constexpr f32 kPad = 12.0f;
    f32 y = b.y + kPad;

    if (!caption.empty()) {
        if (auto c = ui::MakeText(caption, 11.0f, false, 0.0f)) {
            p.DrawText(*c, Rect{ b.x + kPad, y, b.w - kPad * 2.0f, 15.0f }, captionColor, HAlign::Left,
                       VAlign::Middle);
            y += 18.0f;
        }
    }

    // 大数字 + 单位（单位基线对齐到数字右下）
    std::string big = value;
    if (!unit.empty()) big += " " + unit;
    if (auto v = ui::MakeText(big, 24.0f, true, 0.0f)) {
        p.DrawText(*v, Rect{ b.x + kPad, y, b.w - kPad * 2.0f, 30.0f }, valueColor, HAlign::Left, VAlign::Middle);
        y += 32.0f;
    }

    if (!hint.empty() && y + 14.0f <= b.y + b.h) {
        if (auto h = ui::MakeText(hint, 10.0f, false, 0.0f)) {
            p.DrawText(*h, Rect{ b.x + kPad, y, b.w - kPad * 2.0f, 14.0f }, hintColor, HAlign::Left, VAlign::Middle);
        }
    }
}

// ===========================================================================
// StatusLight
// ===========================================================================

Size StatusLight::MeasureOverride(Size available) {
    auto txt = ui::MakeText(text, 12.0f, false, 0.0f);
    const f32 tw = txt ? txt->GetSize().w : 0.0f;
    const f32 w = dotRadius * 2.0f + 8.0f + tw + 4.0f;
    return Size{ available.w > 0.0f ? available.w : w, 20.0f };
}

void StatusLight::Render(Painter& p) {
    const Rect b = absBounds;
    const f32 cy = b.y + b.h * 0.5f;
    const Point dot{ b.x + dotRadius + 2.0f, cy };

    Color c = theme::Tok(ThemeToken::TextMuted);
    if (status == "ok") c = theme::Tok(ThemeToken::Success);
    else if (status == "warn") c = theme::Tok(ThemeToken::Warning);
    else if (status == "error") c = theme::Tok(ThemeToken::Danger);

    // 半透明光晕：状态灯在深色面板上靠这个"亮起来"
    p.FillCircle(dot, dotRadius + 2.0f, c.WithAlpha(0.22f));
    p.FillCircle(dot, dotRadius, c);

    if (!text.empty()) {
        if (auto t = ui::MakeText(text, 12.0f, false, 0.0f)) {
            p.DrawText(*t, Rect{ dot.x + dotRadius + 6.0f, b.y, std::max(10.0f, b.w - dotRadius * 2.0f - 12.0f), b.h },
                       textColor, HAlign::Left, VAlign::Middle);
        }
    }
}

// ===========================================================================
// ProgressRing
// ===========================================================================

Size ProgressRing::MeasureOverride(Size available) {
    (void)available;
    return Size{ 72.0f, 72.0f };
}

void ProgressRing::Render(Painter& p) {
    const Rect b = absBounds;
    const f32 radius = std::min(b.w, b.h) * 0.5f - ringWidth * 0.5f - 1.0f;
    if (radius <= 1.0f) return;
    const Point center{ b.x + b.w * 0.5f, b.y + b.h * 0.5f };

    p.StrokeAnnulus(center, radius, radius, -90.0f, 360.0f, trackColor, ringWidth);
    const f32 k = Clamp01(value);
    if (k > 0.001f) p.StrokeAnnulus(center, radius, radius, -90.0f, 360.0f * k, fillColor, ringWidth);

    if (showPercent) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(k * 100.0f + 0.5f));
        if (auto t = ui::MakeText(buf, 13.0f, true, 0.0f)) {
            p.DrawText(*t, Rect{ b.x, b.y, b.w, b.h }, textColor, HAlign::Center, VAlign::Middle);
        }
    }
}

// ===========================================================================
// 元对象注册
// ===========================================================================

void RegisterChartTypes() {
    (void)LineChart::StaticType();
    (void)BarChart::StaticType();
    (void)Gauge::StaticType();
    (void)StatCard::StaticType();
    (void)StatusLight::StaticType();
    (void)ProgressRing::StaticType();
}

WP_TYPE_BEGIN(LineChart, "LineChart", Element)
    WP_PROP(ti, LineChart, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, LineChart, "area", area, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP(ti, LineChart, "lineWidth", lineWidth, wp::Value::From(2.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, LineChart, "showGrid", showGrid, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP(ti, LineChart, "referenceLines", referenceLines, wp::Value::From(std::string()),
            wp::Prop_AffectsRender);
    WP_PROP(ti, LineChart, "referenceLabels", referenceLabels, wp::Value::From(std::string()),
            wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, LineChart, "lineColor", lineColor, ThemeToken::Accent, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, LineChart, "gridColor", gridColor, ThemeToken::Divider, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, LineChart, "textColor", textColor, ThemeToken::TextSecondary, wp::Prop_AffectsRender);
WP_TYPE_END()

WP_TYPE_BEGIN(BarChart, "BarChart", Element)
    WP_PROP(ti, BarChart, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, BarChart, "barGap", barGap, wp::Value::From(4.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, BarChart, "cornerRadius", cornerRadius, wp::Value::From(2.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, BarChart, "showValues", showValues, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, BarChart, "barColor", barColor, ThemeToken::Accent, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, BarChart, "gridColor", gridColor, ThemeToken::Divider, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, BarChart, "textColor", textColor, ThemeToken::TextSecondary, wp::Prop_AffectsRender);
WP_TYPE_END()

WP_TYPE_BEGIN(Gauge, "Gauge", Element)
    WP_PROP(ti, Gauge, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "unit", unit, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "minimum", minimum, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "maximum", maximum, wp::Value::From(100.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "value", value, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "decimals", decimals, wp::Value::From(0), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "startAngle", startAngle, wp::Value::From(-90.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "spanAngle", spanAngle, wp::Value::From(270.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, Gauge, "ringWidth", ringWidth, wp::Value::From(10.0f), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Gauge, "trackColor", trackColor, ThemeToken::Track, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Gauge, "fillColor", fillColor, ThemeToken::Accent, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Gauge, "textColor", textColor, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Gauge, "captionColor", captionColor, ThemeToken::TextSecondary, wp::Prop_AffectsRender);
WP_TYPE_END()

WP_TYPE_BEGIN(StatCard, "StatCard", Element)
    WP_PROP(ti, StatCard, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, StatCard, "value", value, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, StatCard, "unit", unit, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, StatCard, "hint", hint, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, StatCard, "cornerRadius", cornerRadius, wp::Value::From(8.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, StatCard, "shadow", shadow, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP(ti, StatCard, "shadowBlur", shadowBlur, wp::Value::From(10.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, StatCard, "shadowOffsetY", shadowOffsetY, wp::Value::From(3.0f), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, StatCard, "background", background, ThemeToken::CardBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, StatCard, "borderColor", borderColor, ThemeToken::CardBorder, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, StatCard, "captionColor", captionColor, ThemeToken::TextSecondary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, StatCard, "valueColor", valueColor, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, StatCard, "hintColor", hintColor, ThemeToken::TextMuted, wp::Prop_AffectsRender);
WP_TYPE_END()

WP_TYPE_BEGIN(StatusLight, "StatusLight", Element)
    WP_PROP(ti, StatusLight, "text", text, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, StatusLight, "status", status, wp::Value::From(std::string("idle")), wp::Prop_AffectsRender);
    WP_PROP(ti, StatusLight, "dotRadius", dotRadius, wp::Value::From(4.5f), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, StatusLight, "textColor", textColor, ThemeToken::TextSecondary, wp::Prop_AffectsRender);
WP_TYPE_END()

WP_TYPE_BEGIN(ProgressRing, "ProgressRing", Element)
    WP_PROP(ti, ProgressRing, "value", value, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, ProgressRing, "ringWidth", ringWidth, wp::Value::From(8.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, ProgressRing, "showPercent", showPercent, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ProgressRing, "trackColor", trackColor, ThemeToken::Track, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ProgressRing, "fillColor", fillColor, ThemeToken::Accent, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ProgressRing, "textColor", textColor, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
WP_TYPE_END()

}  // namespace wp
