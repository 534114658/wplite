#include "ui/containers/grid.h"

#include "ui/ui_util.h"

#include <algorithm>
#include <cstdlib>

namespace wp {

namespace {
// Auto 轨道测量时的宽松上限：让控件自然算内容尺寸，而不是被 0 压成最小
constexpr f32 kAutoProbe = 1.0e5f;
}  // namespace

std::vector<Grid::Track> Grid::ParseTracks(const std::string& spec) {
    std::vector<Track> out;
    const std::vector<std::string> parts = ui::SplitList(spec);
    out.reserve(parts.size());
    for (const auto& raw : parts) {
        Track t;
        const std::string s = ui::Trim(raw);
        if (s.empty()) continue;
        if (s == "Auto" || s == "auto") {
            t.kind = Track::Kind::Auto;
        } else if (s.back() == '*') {
            t.kind = Track::Kind::Star;
            // "*" = 1*；"1.5*" = 1.5*
            const std::string num = s.substr(0, s.size() - 1);
            t.value = num.empty() ? 1.0f : static_cast<f32>(std::atof(num.c_str()));
            if (!(t.value > 0.0f)) t.value = 1.0f;
        } else {
            t.kind = Track::Kind::Fixed;
            t.value = static_cast<f32>(std::atof(s.c_str()));
            if (t.value < 0.0f) t.value = 0.0f;
        }
        out.push_back(t);
    }
    if (out.empty()) out.push_back(Track{});  // 空定义 = 单条 star 轨道，不是"没有轨道"
    return out;
}

void Grid::EnsureTracks() const {
    if (rows != rowsFrom_) {
        rowTracks_ = ParseTracks(rows);
        rowsFrom_ = rows;
    }
    if (cols != colsFrom_) {
        colTracks_ = ParseTracks(cols);
        colsFrom_ = cols;
    }
}

f32 Grid::TrackOffset(const std::vector<f32>& sizes, f32 gap, i32 index, f32 origin) {
    f32 x = origin;
    const i32 n = std::min(index, static_cast<i32>(sizes.size()));
    for (i32 i = 0; i < n; ++i) x += sizes[static_cast<size_t>(i)] + gap;
    return x;
}

f32 Grid::TrackSpan(const std::vector<f32>& sizes, f32 gap, i32 index, i32 span) {
    if (index < 0 || index >= static_cast<i32>(sizes.size())) return 0.0f;
    const i32 last = std::min(index + std::max(1, span), static_cast<i32>(sizes.size()));
    f32 w = 0.0f;
    for (i32 i = index; i < last; ++i) w += sizes[static_cast<size_t>(i)];
    if (last - index > 1) w += gap * static_cast<f32>(last - index - 1);
    return w;
}

Size Grid::MeasureOverride(Size available) {
    EnsureTracks();

    const i32 nCols = static_cast<i32>(colTracks_.size());
    const i32 nRows = static_cast<i32>(rowTracks_.size());
    const f32 innerW = available.w > 0.0f ? std::max(0.0f, available.w - padding * 2.0f) : 0.0f;
    const f32 innerH = (available.h > 0.0f && available.h < kAutoProbe) ? std::max(0.0f, available.h - padding * 2.0f) : 0.0f;

    colSizes_.assign(static_cast<size_t>(nCols), 0.0f);
    rowSizes_.assign(static_cast<size_t>(nRows), 0.0f);

    // ---- 第一趟：固定轨道直接定死 ----
    for (i32 i = 0; i < nCols; ++i) {
        if (colTracks_[static_cast<size_t>(i)].kind == Track::Kind::Fixed)
            colSizes_[static_cast<size_t>(i)] = colTracks_[static_cast<size_t>(i)].value;
    }
    for (i32 i = 0; i < nRows; ++i) {
        if (rowTracks_[static_cast<size_t>(i)].kind == Track::Kind::Fixed)
            rowSizes_[static_cast<size_t>(i)] = rowTracks_[static_cast<size_t>(i)].value;
    }

    // ---- 第二趟：Auto 轨道按内容撑开 ----
    // 只测"跨了 Auto 轨道"的元素；纯 Star 的元素等 Star 分完再测（见第三趟）。
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const i32 col = std::clamp(c->gridColumn, 0, nCols - 1);
        const i32 row = std::clamp(c->gridRow, 0, nRows - 1);
        const i32 cEnd = std::min(col + std::max(1, c->gridColumnSpan), nCols);
        const i32 rEnd = std::min(row + std::max(1, c->gridRowSpan), nRows);

        bool touchesAutoW = false;
        bool touchesAutoH = false;
        for (i32 i = col; i < cEnd; ++i) {
            if (colTracks_[static_cast<size_t>(i)].kind == Track::Kind::Auto) touchesAutoW = true;
        }
        for (i32 i = row; i < rEnd; ++i) {
            if (rowTracks_[static_cast<size_t>(i)].kind == Track::Kind::Auto) touchesAutoH = true;
        }
        if (!touchesAutoW && !touchesAutoH) continue;

        // 宽度方向只让叶子控件撑开 Auto 列。
        // 容器（HStack/VStack/Grid）的 Measure 契约是「available.w > 0 就返回 available.w」，
        // 给探测上限会把 Auto 列撑成 100000（实测 colSizes=[100000,0,140]，星号列被挤成 0）；
        // 给 0 又因为 flex 子元素分不到宽度而算出 0。两个都不对，所以直接跳过。
        // 高度方向所有元素都参与 —— 控件对高度的契约是"返回内容高度"，比较可靠。
        if (touchesAutoW && !c->ownedChildren.empty()) touchesAutoW = false;

        // 探测尺寸：Auto 方向给 0（让叶子控件走"按内容"分支），另一方向给已定的总和
        const f32 probeW = touchesAutoW ? 0.0f : TrackSpan(colSizes_, spacing, col, cEnd - col);
        const f32 probeH = touchesAutoH ? 0.0f : TrackSpan(rowSizes_, spacing, row, rEnd - row);
        const Size cs = c->Measure(Size{ probeW, probeH });

        // 把需求摊到它跨的 Auto 轨道上。跨多条时按条数均分 ——
        // 精确做法是"每列内容单独测量"，但 Grid 只拿到子元素整体的 desiredSize，
        // 均分是唯一不引入额外布局趟的近似。参数面板的 Auto 列基本都是单条跨度。
        i32 autoWCount = 0;
        for (i32 i = col; i < cEnd; ++i)
            if (colTracks_[static_cast<size_t>(i)].kind == Track::Kind::Auto) ++autoWCount;
        if (autoWCount > 0) {
            const f32 share = cs.w / static_cast<f32>(autoWCount);
            for (i32 i = col; i < cEnd; ++i) {
                if (colTracks_[static_cast<size_t>(i)].kind == Track::Kind::Auto)
                    colSizes_[static_cast<size_t>(i)] = std::max(colSizes_[static_cast<size_t>(i)], share);
            }
        }

        i32 autoHCount = 0;
        for (i32 i = row; i < rEnd; ++i)
            if (rowTracks_[static_cast<size_t>(i)].kind == Track::Kind::Auto) ++autoHCount;
        if (autoHCount > 0) {
            const f32 share = cs.h / static_cast<f32>(autoHCount);
            for (i32 i = row; i < rEnd; ++i) {
                if (rowTracks_[static_cast<size_t>(i)].kind == Track::Kind::Auto)
                    rowSizes_[static_cast<size_t>(i)] = std::max(rowSizes_[static_cast<size_t>(i)], share);
            }
        }
    }

    // ---- 第三趟：Star 轨道吃掉剩余 ----
    auto distributeStar = [](const std::vector<Track>& tracks, std::vector<f32>& sizes, f32 total,
                             f32 gap) {
        f32 used = 0.0f;
        f32 starWeight = 0.0f;
        for (size_t i = 0; i < tracks.size(); ++i) {
            used += sizes[i];
            if (tracks[i].kind == Track::Kind::Star) starWeight += tracks[i].value;
        }
        if (tracks.size() > 1) used += gap * static_cast<f32>(tracks.size() - 1);
        const f32 remain = std::max(0.0f, total - used);
        if (!(starWeight > 0.0f)) return;
        for (size_t i = 0; i < tracks.size(); ++i) {
            if (tracks[i].kind == Track::Kind::Star) sizes[i] = remain * tracks[i].value / starWeight;
        }
    };

    if (innerW > 0.0f) distributeStar(colTracks_, colSizes_, innerW, spacing);
    if (innerH > 0.0f) distributeStar(rowTracks_, rowSizes_, innerH, spacing);

    // ---- 第四趟：拿到最终轨道尺寸后再测一遍所有子元素 ----
    // 第三趟之前子元素拿到的可能是宽松探测值，desiredSize 不能直接用（会撑爆 Arrange）。
    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const i32 col = std::clamp(c->gridColumn, 0, nCols - 1);
        const i32 row = std::clamp(c->gridRow, 0, nRows - 1);
        const i32 cSpan = std::max(1, c->gridColumnSpan);
        const i32 rSpan = std::max(1, c->gridRowSpan);
        c->Measure(Size{ TrackSpan(colSizes_, spacing, col, cSpan), TrackSpan(rowSizes_, spacing, row, rSpan) });
    }

    const f32 totalW = TrackOffset(colSizes_, spacing, nCols, 0.0f) + (nCols > 0 ? colSizes_.back() : 0.0f);
    const f32 totalH = TrackOffset(rowSizes_, spacing, nRows, 0.0f) + (nRows > 0 ? rowSizes_.back() : 0.0f);
    const f32 outW = available.w > 0.0f ? available.w : totalW + padding * 2.0f;
    const f32 outH = height > 0.0f ? height : (available.h > 0.0f && available.h < kAutoProbe
                                                   ? available.h
                                                   : totalH + padding * 2.0f);
    return Size{ outW, outH };
}

void Grid::ArrangeOverride(Size finalSize) {
    EnsureTracks();

    const i32 nCols = static_cast<i32>(colTracks_.size());
    const i32 nRows = static_cast<i32>(rowTracks_.size());

    // 最终尺寸可能和测量时不同（父容器换了剩余空间）：重算 Star 轨道
    f32 usedW = 0.0f, usedH = 0.0f, starW = 0.0f, starH = 0.0f;
    for (size_t i = 0; i < colSizes_.size(); ++i) {
        usedW += colSizes_[i];
        if (colTracks_[i].kind == Track::Kind::Star) starW += colTracks_[i].value;
    }
    for (size_t i = 0; i < rowSizes_.size(); ++i) {
        usedH += rowSizes_[i];
        if (rowTracks_[i].kind == Track::Kind::Star) starH += rowTracks_[i].value;
    }
    if (nCols > 1) usedW += spacing * static_cast<f32>(nCols - 1);
    if (nRows > 1) usedH += spacing * static_cast<f32>(nRows - 1);

    const f32 innerW = std::max(0.0f, finalSize.w - padding * 2.0f);
    const f32 innerH = std::max(0.0f, finalSize.h - padding * 2.0f);
    if (starW > 0.0f) {
        const f32 remain = std::max(0.0f, innerW - (usedW - [&] {
            f32 s = 0.0f;
            for (size_t i = 0; i < colSizes_.size(); ++i)
                if (colTracks_[i].kind == Track::Kind::Star) s += colSizes_[i];
            return s;
        }()));
        for (size_t i = 0; i < colSizes_.size(); ++i)
            if (colTracks_[i].kind == Track::Kind::Star) colSizes_[i] = remain * colTracks_[i].value / starW;
    }
    if (starH > 0.0f) {
        const f32 remain = std::max(0.0f, innerH - (usedH - [&] {
            f32 s = 0.0f;
            for (size_t i = 0; i < rowSizes_.size(); ++i)
                if (rowTracks_[i].kind == Track::Kind::Star) s += rowSizes_[i];
            return s;
        }()));
        for (size_t i = 0; i < rowSizes_.size(); ++i)
            if (rowTracks_[i].kind == Track::Kind::Star) rowSizes_[i] = remain * rowTracks_[i].value / starH;
    }

    for (auto& c : ownedChildren) {
        if (!c->visible) continue;
        const i32 col = std::clamp(c->gridColumn, 0, nCols - 1);
        const i32 row = std::clamp(c->gridRow, 0, nRows - 1);
        const i32 cSpan = std::max(1, c->gridColumnSpan);
        const i32 rSpan = std::max(1, c->gridRowSpan);

        const f32 x = TrackOffset(colSizes_, spacing, col, absBounds.x + padding);
        const f32 y = TrackOffset(rowSizes_, spacing, row, absBounds.y + padding);
        const f32 w = TrackSpan(colSizes_, spacing, col, cSpan);
        const f32 h = TrackSpan(rowSizes_, spacing, row, rSpan);

        // 元素自己写了 width/height 时以它为准（和 HStack 一致）
        c->Arrange(Rect{ x, y, c->width > 0.0f ? c->width : w, c->height > 0.0f ? c->height : h });
    }
}

void Grid::Render(Painter& p) {
    RenderBackground(p);
    if (showLines) {
        // 调试线框：定位"某个控件跑到别的格子"这类问题时，靠它一眼看出来
        const Color line = theme::Tok(ThemeToken::CardBorder);
        const i32 nCols = static_cast<i32>(colSizes_.size());
        const i32 nRows = static_cast<i32>(rowSizes_.size());
        for (i32 i = 1; i < nCols; ++i) {
            const f32 x = TrackOffset(colSizes_, spacing, i, absBounds.x + padding) - spacing * 0.5f;
            p.StrokeLine(Point{ x, absBounds.y }, Point{ x, absBounds.y + absBounds.h }, line, 1.0f);
        }
        for (i32 i = 1; i < nRows; ++i) {
            const f32 y = TrackOffset(rowSizes_, spacing, i, absBounds.y + padding) - spacing * 0.5f;
            p.StrokeLine(Point{ absBounds.x, y }, Point{ absBounds.x + absBounds.w, y }, line, 1.0f);
        }
    }
    for (auto& c : ownedChildren) {
        if (c->visible) c->Render(p);
    }
}

WP_TYPE_BEGIN(Grid, "Grid", Element)
    WP_PROP(ti, Grid, "rows", rows, wp::Value::From(std::string("*")), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Grid, "cols", cols, wp::Value::From(std::string("*")), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Grid, "spacing", spacing, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Grid, "padding", padding, wp::Value::From(0.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Grid, "showLines", showLines, wp::Value::From(false), wp::Prop_AffectsRender);
WP_TYPE_END()

}  // namespace wp
