// 日志视图：多行只读文本，支持鼠标选中 + Ctrl+C 复制，追加内容自动滚到底。
//
// 为什么单独做一个控件而不是给 TextBox 加 multiline：
//   TextBox 是"单行输入框"，带数字校验、Esc 还原、正负号限制等输入语义；
//   日志区只需要展示 + 选中复制，两者交互模型几乎不重叠，混在一起会互相牵制。
//
// 为什么能省掉 TextLayout 的命中测试：
//   日志用等宽字体（Consolas），字符宽度固定，所以 (x,y) → (行,列) 直接除就行，
//   不需要 IDWriteTextLayout::HitTestPoint。CJK 按双宽计算（日志里中英混排也基本对）。
#pragma once

#include "ui/element.h"

#include <string>
#include <vector>

namespace wp {

class LogView : public Element {
public:
    std::string text;              // 全部内容（'\n' 分行）。直接赋值也可以，会自动重排
    f32 fontSize = 12.0f;
    bool monospace = true;         // 用 Consolas；关掉则用默认 UI 字体
    bool autoScroll = true;        // 追加后自动滚到底部
    f32 padding = 8.0f;
    f32 lineHeight = 18.0f;
    // 行数上限：0 = 不限。>0 时 Append 超出会从头部裁掉最旧的行（文本和行缓存一起裁）。
    // 日志接管道/长时间跑时建议设一个（如 2000），否则 text 会一直涨。
    i32 maxLines = 0;
    // 默认用 PopoverBg 而不是 ImageBg：
    // ImageBg 是"图片预览区"的深色（#2B2B2B），日志区是文本输出区，放浅色主题里像嵌了块黑画布。
    // PopoverBg 是白/极浅（浅色主题 #FFFFFF、深色主题 #252526），配 TextPrimary 正好成对。
    Color background = theme::Tok(ThemeToken::PopoverBg);
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    // 同 TextBox：用 SelectionBg 而不是 Accent（Accent 是浅灰，选区看不出来）
    Color selectionBackground = theme::Tok(ThemeToken::SelectionBg);
    Color selectionForeground = theme::Tok(ThemeToken::AccentText);
    Color border = theme::Tok(ThemeToken::CardBorder);

    LogView();

    // ---- 内容操作 ----
    void AppendLine(const std::string& line);
    void Append(const std::string& chunk); // 原样追加（不补换行），适合接管道输出
    void Clear();

    // ---- 滚动 ----
    void ScrollToBottom();
    void ScrollToTop();

    // ---- 选区 ----
    void SelectAll();
    bool HasSelection() const;
    std::string SelectedText() const; // 选中内容（跨行用 '\n' 连接）
    bool CopySelection();             // 复制到剪贴板；无选区返回 false

    // ---- Element ----
    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    bool OnMouseWheel(Point p, i32 delta) override;
    bool OnKeyDown(i32 vk) override;
    void SetFocused(bool f) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(LogView)

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;

private:
    struct Pos {
        i32 line = 0;
        i32 col = 0; // 字节偏移（UTF-8）
        bool operator<(const Pos& o) const { return line < o.line || (line == o.line && col < o.col); }
        bool operator==(const Pos& o) const { return line == o.line && col == o.col; }
    };

    const std::vector<std::string>& Lines() const;
    void InvalidateLines();
    void AppendRaw(const std::string& chunk); // 追加并维护行数缓存（不重扫全文）
    void TrimToMaxLines();                    // maxLines > 0 时从头部裁掉最旧的行
    f32 CharWidth() const;
    f32 ContentHeight() const;
    f32 MaxScroll() const;
    Rect ViewRect() const;

    Pos PosAt(Point p) const;
    void NormalizeSelection() const; // 保证 selStart_ <= selEnd_

    void EnsureCaretVisible();

    mutable std::vector<std::string> lines_;
    mutable bool linesDirty_ = true;
    mutable std::string cachedText_;
    // 行数缓存：Append 时增量维护，避免每追加一行都触发 Lines() 全量重建。
    // 只有 linesDirty_ 时才需要重算（直接给 text 赋值会走到这条路径）。
    mutable i32 lineCount_ = 1;
    mutable bool lineCountDirty_ = true;

    mutable Pos selAnchor_{};
    mutable Pos selCaret_{};
    mutable bool normalized_ = false;
    mutable Pos selFrom_{}; // 规范化后的起止（缓存）
    mutable Pos selTo_{};

    f32 scrollY_ = 0.0f;
    // 是否"粘"在底部。Append 时置位；用户手动向上滚后清除。
    // 为什么不在 Append 里直接滚：OnLayoutLoaded 时 absBounds 还是 0，
    // MaxScroll() 返回 0，滚了等于没滚 —— 必须在 Arrange 之后再补一次。
    bool stickToBottom_ = true;
    bool focused_ = false;
    bool dragging_ = false;
};

} // namespace wp
