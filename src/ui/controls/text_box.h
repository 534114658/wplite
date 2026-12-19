// 单行文本输入框：数字校验、Enter 提交、Esc 还原、光标移动、鼠标/Shift 选区。
//
// 提交语义（对应 WpfApp1 抓边页的"间隔/强度/第几条边"）：
//   - 编辑期间只改内部 text，不通知外部（避免每敲一个字符就重跑算法）
//   - Enter / 失焦 → Commit()：校验 → 钳制范围 → 格式化 → OnPropertyChanged("text")
//     绑定此时才把值写回 ViewModel
//   - Esc → 丢弃编辑，回到上次提交的值
//
// 选区语义（和 WPF TextBox 一致）：
//   - 按下拖动选择，anchor_ 固定在按下点，caret_ 跟着鼠标走
//   - Shift + ←/→/Home/End 扩展选区；单独方向键移动光标并清空选区
//   - Ctrl+A 全选；输入字符 / Backspace / Delete 有选区时先删选区
#pragma once

#include "ui/element.h"

#include <string>
#include <utility>
#include <vector>

namespace wp {

class TextBox : public Element {
public:
    std::string caption;
    std::string text;
    std::string placeholder;
    bool numeric = false;   // 只允许 0-9 . -
    f32 minimum = 0.0f;     // maximum > minimum 时启用范围钳制
    f32 maximum = 0.0f;
    i32 decimals = 2;
    f32 fontSize = 13.0f;
    // 光标色。原来是 caretColor(#E1E1E1 浅灰)，在 ChipBg(#EDEDED) 上差 12/255，光标看不见。
    // 光标必须和文字同色系（TextPrimary），否则浅色主题下等于没有。
    Color caretColor = theme::Tok(ThemeToken::TextPrimary);
    Color background = theme::Tok(ThemeToken::ChipBg);
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    // 校验错误文本。空 = 无错误。可绑定：外层 TextBlock 写
    //   text="{Binding Path=..., ...}" 不行（那是另一个 VM），但可以直接绑到同一 VM 的提示字段，
    //   或者由宿主读它显示在状态栏。控件自己也会把它画进输入框右侧。
    std::string errorText = "";

    TextBox();

    // ---- 选区（只读控件常规能力，之前只有键盘/鼠标路径，没有对外 API）----
    void SelectAll();                  // 全选（Ctrl+A 走的也是这条）
    bool HasSelectionPub() const;      // 有选区？（对外版，内部 HasSelection 是 private）
    std::string SelectedText() const;

    void Render(Painter& p) override;
    void CopyRuntimeStateFrom(const Element* src) override {
        // text 也搬：它虽是属性，但 TypedText 场景下"用户正在编辑的内容"就是运行时状态。
        // 热重载时把输入框清回 XML 原值是很难受的（实测第一版就是这样，用户刚打的字全丢）。
        // 代价：改 XML 里的 text 属性不会立刻反映到有 id 且被编辑过的输入框上——
        // 这个取舍可以接受，因为改 text 的典型目的是改初始值，用户本来就要重启验证。
        auto* o = dynamic_cast<const TextBox*>(src);
        if (!o) return;
        text = o->text;
        caret_ = std::min(o->caret_, text.size());
        anchor_ = std::min(o->anchor_, text.size());
    }
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseUp(Point p) override;
    bool OnKeyDown(i32 vk) override;
    bool OnChar(u32 codepoint) override;
    void SetFocused(bool f) override;
    bool WantsHandCursor(Point p) const override;
    void OnPropertyChanged(const char* name) override;
    WP_OBJECT_BODY(TextBox)

    // ---- IME 组字 ----
    bool GetImeCaretRect(Rect& out) const override;
    void OnImeComposition(const std::wstring& pending, i32 caret) override;
    void OnImeResult(const std::wstring& accepted) override;
    void OnImeCancel() override;

protected:
    Size MeasureOverride(Size available) override;

private:
    Rect EditRect() const;     // 右侧输入框
    void Commit();             // 校验并提交
    void SetError(const std::string& msg);  // 设置/清除校验错误
    bool AcceptChar(u32 cp) const;

    // ---- 选区 ----
    bool HasSelection() const { return caret_ != anchor_; }
    size_t SelStart() const { return caret_ < anchor_ ? caret_ : anchor_; }
    size_t SelEnd() const { return caret_ < anchor_ ? anchor_ : caret_; }
    void DeleteSelection();
    void MoveCaretTo(size_t pos, bool extend);
    void MarkTextDirty();      // text 变了 → 位置缓存失效
    void InsertText(const std::string& s); // 光标处插入（粘贴用）：过滤换行/控制字符

    // ---- 光标定位（缓存每个码点边界的 x，避免拖动时 O(n²) 反复排版）----
    void EnsureCaretX() const;
    f32 XAtByte(size_t byteOffset) const;
    size_t HitTestCaret(Point p) const;

    std::string committed_; // 上次提交的值（Esc 还原 / 校验失败回退）
    size_t caret_ = 0;      // UTF-8 字节偏移，永远落在码点边界
    size_t anchor_ = 0;     // 选区锚点（拖动/Shift 扩展时保持不动）
    bool dragging_ = false; // 鼠标正在拖选

    // ---- IME 组字状态 ----
    // 组字串不写进 text：用户在输入法里按 Esc 应该什么都不留，
    // 混进 text 就得靠"记住原值再还原"，那是自找麻烦。
    std::string composition_;      // 当前组字串（UTF-8，内联绘制用）
    size_t compositionCaret_ = 0;  // 组字串内的光标（UTF-8 字节偏移）

    mutable std::vector<std::pair<size_t, f32>> caretX_; // (字节偏移, 相对文本起点的 x)
    mutable bool caretXDirty_ = true;
};

} // namespace wp
