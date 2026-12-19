#include "ui/controls/log_view.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>

#include <windows.h>

// windows.h 会把 DrawText 定义成 DrawTextW 宏，污染 Painter::DrawText
#ifdef DrawText
#undef DrawText
#endif

namespace wp {

namespace {

// Consolas 的字符宽度约为字号的 0.55 倍，取 0.6 略宽保证不重叠
constexpr f32 kMonoCharRatio = 0.6f;

// maxLines 裁剪的松弛行数：超出这么多行才裁一次，避免"每次追加都 O(全文)"
// 64 的依据（来自实际使用场景）：下游日志一次初始化会写入
// 20~40 行 FDINFO，kTrimSlack 必须 > 一次批量写入的行数，否则初始化途中就触发裁剪、
// 把摊还 O(全文/64) 退化回准 O(n²)。64 = 2 倍裕量，再大只是浪费内存（每行 ~120B，多 64 行 ≈ 8KB）。
constexpr i32 kTrimSlack = 64;

bool IsWideCodepoint(u32 cp) {
    // CJK 统一表意文字 + 全角标点 + 假名/谚文：等宽字体里占两个字符宽
    return (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
           (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF60) ||
           (cp >= 0xFFE0 && cp <= 0xFFE6);
}


std::wstring WideOf(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

} // namespace

LogView::LogView() {
    focusable = true;
    text.clear();
}

// ==================== 内容 ====================

const std::vector<std::string>& LogView::Lines() const {
    if (!linesDirty_ && cachedText_ == text) return lines_;
    lines_.clear();
    std::string cur;
    for (char ch : text) {
        if (ch == '\n') {
            lines_.push_back(cur);
            cur.clear();
        } else if (ch != '\r') {
            cur.push_back(ch);
        }
    }
    lines_.push_back(cur); // 最后一行（可能是空的）
    linesDirty_ = false;
    cachedText_ = text;
    lineCount_ = static_cast<i32>(lines_.size());
    lineCountDirty_ = false;
    return lines_;
}

void LogView::InvalidateLines() {
    linesDirty_ = true;
    lineCountDirty_ = true;
    InvalidateMeasure();
    InvalidateVisual();
}

// 追加一段内容并维护行数缓存。
// 关键：不要在 Append 路径上调用 Lines() —— 那会把"追加一行"变成"重扫+拷贝全文"。
// 这里只统计新内容里的换行数，O(chunk)。
void LogView::AppendRaw(const std::string& chunk) {
    if (chunk.empty()) return;
    // 只在"行数还没对齐"时重建一次（即外部直接给 text 赋值过之后）。
    // 注意：这里**不能**判 linesDirty_ —— 那是"渲染需要重排"的标志，
    // 每次追加都会置位，拿它当前置条件等于每次追加都全量重扫全文，O(chunk) 就白做了。
    if (lineCountDirty_) {
        Lines();
    }
    text += chunk;
    for (char c : chunk) {
        if (c == '\n') ++lineCount_;
    }
    linesDirty_ = true;        // 行内容需要重排（渲染时才真正重建）
    lineCountDirty_ = false;   // 行数已经准确，ScrollToBottom 不必重建
    InvalidateMeasure();
    InvalidateVisual();
}

void LogView::TrimToMaxLines() {
    if (maxLines <= 0) return;
    // 攒一批再裁，不要每次 Append 都裁。
    // 每次追加都裁的话，count(text) + erase 是 O(全文)，AppendRaw 好不容易做到的
    // O(chunk) 会被这里抵消掉，持续写日志又变成 O(n²)。
    // 超过 maxLines + kTrimSlack 才裁一次，一次裁回 maxLines —— 摊还 O(全文/64)。
    if (lineCount_ <= maxLines + kTrimSlack) return;

    i32 toDrop = lineCount_ - maxLines;
    size_t cut = 0;
    while (toDrop > 0 && cut < text.size()) {
        const size_t nl = text.find('\n', cut);
        if (nl == std::string::npos) break;
        cut = nl + 1;
        --toDrop;
    }
    if (cut == 0) return;
    text.erase(0, cut);
    // 裁剪后按实际内容重算行数（裁剪本身不是热路径，O(n) 可以接受）
    lineCount_ = static_cast<i32>(std::count(text.begin(), text.end(), '\n')) + 1;
    linesDirty_ = true;
    lineCountDirty_ = false;
}

void LogView::AppendLine(const std::string& line) {
    if (!text.empty() && text.back() != '\n') {
        AppendRaw("\n");
    }
    AppendRaw(line + "\n");
    TrimToMaxLines();
    if (autoScroll) ScrollToBottom();
}

void LogView::Append(const std::string& chunk) {
    AppendRaw(chunk);
    TrimToMaxLines();
    if (autoScroll) ScrollToBottom();
}

void LogView::Clear() {
    text.clear();
    selAnchor_ = selCaret_ = Pos{};
    scrollY_ = 0.0f;
    InvalidateLines();
}

// ==================== 布局 ====================

f32 LogView::CharWidth() const {
    // 等宽字体近似值；monospace=false 时文本仍按这个宽度算选区，
    // 只影响选中框的精确度，不影响阅读
    return fontSize * kMonoCharRatio;
}

f32 LogView::ContentHeight() const {
    // 用行数缓存，不触发 Lines() 重建 —— 这是一次 Append 从 O(全文) 降到 O(chunk) 的关键
    if (lineCountDirty_) {
        Lines(); // 重算行数（同时会把 lineCount_ 填好）
    }
    return static_cast<f32>(lineCount_) * lineHeight + padding * 2.0f;
}

f32 LogView::MaxScroll() const {
    const f32 viewH = std::max(0.0f, absBounds.h - padding * 2.0f);
    return std::max(0.0f, ContentHeight() - padding * 2.0f - viewH);
}

Rect LogView::ViewRect() const {
    return Rect{ absBounds.x + padding, absBounds.y + padding, std::max(0.0f, absBounds.w - padding * 2.0f),
                 std::max(0.0f, absBounds.h - padding * 2.0f) };
}

void LogView::ArrangeOverride(Size finalSize) {
    Element::ArrangeOverride(finalSize);
    // 布局完成后补滚一次：OnLayoutLoaded 里 Append 时 absBounds 还是 0，
    // 那时算出来的 MaxScroll 是 0，滚到底等于没滚（日志停在开头就是这个原因）。
    if (stickToBottom_ && autoScroll) scrollY_ = MaxScroll();
}

Size LogView::MeasureOverride(Size available) {
    const f32 h = std::min(ContentHeight(), available.h > 0.0f ? available.h : ContentHeight());
    return Size{ available.w > 0.0f ? available.w : 320.0f, h };
}

// ==================== 座标换算 ====================

LogView::Pos LogView::PosAt(Point p) const {
    const auto& lines = Lines();
    if (lines.empty()) return Pos{};

    const Rect view = ViewRect();
    const f32 y = p.y - view.y + scrollY_;
    i32 line = static_cast<i32>(y / lineHeight);
    line = std::clamp<i32>(line, 0, static_cast<i32>(lines.size()) - 1);

    const std::string& ln = lines[static_cast<size_t>(line)];
    const f32 x = std::max(0.0f, p.x - view.x);

    // 用 DWrite 原生 HitTest 精确换算（与实际渲染同一套测量）。
    // 之前的 "CJK=2×cw" 估算在混合中英文的行里误差随字符数累积，行尾可差出好几个字。
    auto l = ui::MakeText(ln, fontSize, false, 0.0f);
    if (!l) return Pos{ line, 0 };
    return Pos{ line, l->HitTestPoint(x, 0.0f).index };
}

// ==================== 选区 ====================

void LogView::NormalizeSelection() const {
    if (selCaret_ < selAnchor_) {
        selFrom_ = selCaret_;
        selTo_ = selAnchor_;
    } else {
        selFrom_ = selAnchor_;
        selTo_ = selCaret_;
    }
    normalized_ = true;
}

bool LogView::HasSelection() const { return !(selAnchor_ == selCaret_); }

std::string LogView::SelectedText() const {
    if (!HasSelection()) return {};
    if (!normalized_) NormalizeSelection();
    const auto& lines = Lines();
    if (lines.empty()) return {};

    std::string out;
    const i32 fromLine = std::clamp<i32>(selFrom_.line, 0, static_cast<i32>(lines.size()) - 1);
    const i32 toLine = std::clamp<i32>(selTo_.line, 0, static_cast<i32>(lines.size()) - 1);

    for (i32 li = fromLine; li <= toLine; ++li) {
        const std::string& ln = lines[static_cast<size_t>(li)];
        i32 a = (li == fromLine) ? std::clamp<i32>(selFrom_.col, 0, static_cast<i32>(ln.size())) : 0;
        i32 b = (li == toLine) ? std::clamp<i32>(selTo_.col, 0, static_cast<i32>(ln.size())) : static_cast<i32>(ln.size());
        if (b > a) out += ln.substr(static_cast<size_t>(a), static_cast<size_t>(b - a));
        if (li != toLine) out.push_back('\n');
    }
    return out;
}

void LogView::SelectAll() {
    const auto& lines = Lines();
    if (lines.empty()) return;
    selAnchor_ = Pos{ 0, 0 };
    selCaret_ = Pos{ static_cast<i32>(lines.size()) - 1, static_cast<i32>(lines.back().size()) };
    normalized_ = false;
    InvalidateVisual();
}

bool LogView::CopySelection() {
    const std::string sel = SelectedText();
    if (sel.empty()) return false;

    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    const std::wstring w = WideOf(sel);
    const size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* dst = GlobalLock(h)) {
            memcpy(dst, w.c_str(), bytes);
            GlobalUnlock(h);
            SetClipboardData(CF_UNICODETEXT, h);
        } else {
            GlobalFree(h);
        }
    }
    CloseClipboard();
    return true;
}

// ==================== 滚动 ====================

void LogView::ScrollToBottom() {
    stickToBottom_ = true;
    scrollY_ = MaxScroll();
    InvalidateVisual();
}

void LogView::ScrollToTop() {
    scrollY_ = 0.0f;
    InvalidateVisual();
}

void LogView::EnsureCaretVisible() {
    const f32 top = static_cast<f32>(selCaret_.line) * lineHeight;
    const f32 bottom = top + lineHeight;
    const f32 viewH = std::max(0.0f, absBounds.h - padding * 2.0f);
    if (top < scrollY_) {
        scrollY_ = top;
    } else if (bottom > scrollY_ + viewH) {
        scrollY_ = bottom - viewH;
    }
    scrollY_ = std::clamp(scrollY_, 0.0f, MaxScroll());
}

// ==================== 交互 ====================

bool LogView::OnMouseDown(Point p) {
    selAnchor_ = selCaret_ = PosAt(p);
    normalized_ = false;
    dragging_ = true;
    InvalidateVisual();
    return true; // 拿捕获，才能拖选
}

void LogView::OnMouseMove(Point p, bool dragging) {
    if (!dragging || !dragging_) return;
    selCaret_ = PosAt(p);
    normalized_ = false;
    InvalidateVisual();
}

bool LogView::OnMouseWheel(Point, i32 delta) {
    const f32 step = lineHeight * 3.0f;
    scrollY_ -= static_cast<f32>(delta) / 120.0f * step;
    scrollY_ = std::clamp(scrollY_, 0.0f, MaxScroll());
    // 用户往上滚 = 想看历史，别再把视角抢回底部；滚回底部则恢复粘性
    stickToBottom_ = (scrollY_ >= MaxScroll() - 0.5f);
    InvalidateVisual();
    return true;
}

bool LogView::OnKeyDown(i32 vk) {
    const bool ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl && vk == 'A') {
        SelectAll();
        return true;
    }
    if (ctrl && vk == 'C') {
        CopySelection();
        return true;
    }
    // 只读控件不给编辑键任何行为，但方向键滚动还是有用的
    if (vk == VK_UP) {
        scrollY_ = std::max(0.0f, scrollY_ - lineHeight);
        InvalidateVisual();
        return true;
    }
    if (vk == VK_DOWN) {
        scrollY_ = std::min(MaxScroll(), scrollY_ + lineHeight);
        InvalidateVisual();
        return true;
    }
    return false;
}

void LogView::SetFocused(bool f) {
    focused_ = f;
    InvalidateVisual();
}

bool LogView::WantsHandCursor(Point) const { return true; } // 提示可拖选

// ==================== 绘制 ====================

void LogView::Render(Painter& p) {
    const auto& lines = Lines();
    const Rect view = ViewRect();

    // 底色 + 细边（日志区通常嵌在卡片里，浅底能区分出来）
    p.FillRoundRect(absBounds, 8.0f, background);
    if (focused_) {
        p.StrokeRoundRect(absBounds, 8.0f, theme::Tok(ThemeToken::Accent), 1.5f);
    } else {
        p.StrokeRoundRect(absBounds, 8.0f, border, 1.0f);
    }

    p.PushClip(view);

    // 逐行建 layout（可见行）：选区测量与文字绘制共用同一份，不重复创建。
    struct VisibleLine {
        std::shared_ptr<TextLayout> l;  // 空行/越界行为 nullptr
        f32 y;
        const std::string* s;
    };
    std::vector<VisibleLine> vis;
    vis.reserve(32);
    {
        const f32 top = scrollY_;
        const f32 bottom = scrollY_ + view.h;
        for (size_t i = 0; i < lines.size(); ++i) {
            const f32 y = view.y + static_cast<f32>(i) * lineHeight - scrollY_;
            if (static_cast<f32>(i) * lineHeight + lineHeight <= top) continue;
            if (static_cast<f32>(i) * lineHeight >= bottom) break;
            if (lines[i].empty()) {
                vis.push_back(VisibleLine{ nullptr, y, &lines[i] });
                continue;
            }
            vis.push_back(VisibleLine{ ui::MakeText(lines[i], fontSize, false, 0.0f), y, &lines[i] });
        }
    }

    // 选区矩形先铺（在文字下方）。x 用 layout 的精确测量，与拖选命中同一套坐标。
    if (HasSelection()) {
        if (!normalized_) const_cast<LogView*>(this)->NormalizeSelection();
        const f32 cw = CharWidth();
        const i32 fromLine = std::max(0, selFrom_.line);
        const i32 toLine = std::min(static_cast<i32>(lines.size()) - 1, selTo_.line);

        for (const auto& d : vis) {
            if (!d.l) continue;
            const i32 li = static_cast<i32>((d.y - view.y + scrollY_) / lineHeight);
            if (li < fromLine || li > toLine) continue;
            const std::string& ln = *d.s;
            const i32 a = (li == fromLine) ? std::clamp<i32>(selFrom_.col, 0, static_cast<i32>(ln.size())) : 0;
            const i32 b = (li == toLine) ? std::clamp<i32>(selTo_.col, 0, static_cast<i32>(ln.size()))
                                         : static_cast<i32>(ln.size());
            f32 x0 = view.x + d.l->XOfIndex(a);
            f32 x1 = view.x + d.l->XOfIndex(b);
            if (x1 <= x0) x1 = x0 + cw;  // 空选区（比如选中行尾）给一个字符宽
            p.FillRect(Rect{ x0, d.y, x1 - x0, lineHeight }, selectionBackground);
        }
    }

    // 画文字（复用上面建好的 layout）
    for (const auto& d : vis) {
        if (!d.l) continue;
        p.DrawText(*d.l, Rect{ view.x, d.y, view.w, lineHeight }, foreground, HAlign::Left, VAlign::Top);
    }

    p.PopClip();
}

WP_TYPE_BEGIN(LogView, "LogView", Element)
    WP_PROP(ti, LogView, "text", text, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, LogView, "fontSize", fontSize, wp::Value::From(12.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, LogView, "monospace", monospace, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP(ti, LogView, "autoScroll", autoScroll, wp::Value::From(true), wp::Prop_None);
    WP_PROP(ti, LogView, "padding", padding, wp::Value::From(8.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, LogView, "lineHeight", lineHeight, wp::Value::From(18.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, LogView, "maxLines", maxLines, wp::Value::From(0), wp::Prop_None);
    // 默认 PopoverBg（白/极浅），和 foreground 的 TextPrimary 成对：浅底深字 / 深底浅字
    WP_PROP_THEME(ti, LogView, "background", background, ThemeToken::PopoverBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, LogView, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, LogView, "selectionBackground", selectionBackground, ThemeToken::SelectionBg,
                  wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, LogView, "selectionForeground", selectionForeground, ThemeToken::AccentText,
                 wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, LogView, "border", border, ThemeToken::CardBorder, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
