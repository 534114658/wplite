// 文本输入框。四种形态（对标 WPF TextBox / PasswordBox）：
//   - 单行（默认）：数字校验、Enter 提交、Esc 还原、光标移动、鼠标/Shift 选区
//   - 多行（multiline）：Enter 换行、按宽度自动折行、按内容长高（maxHeight 封顶后内部滚动）
//   - 只读（readOnly）：可选中/复制，不接受编辑（WPF IsReadOnly）
//   - 密码（password）：按 ● 显示，Ctrl+C/X 不生效（WPF PasswordBox 语义）
//
// 提交语义（单行）：
//   - 编辑期间只改内部 text，不通知外部（避免每敲一个字符就重跑算法）
//   - Enter / 失焦 → Commit()：校验 → 格式化 → OnPropertyChanged("text")
//   - Esc → 丢弃编辑，回到上次提交的值
//   - 多行：Enter 是换行不是提交；失焦照样 Commit（数值校验对多行无意义，直接回写）
//
// 选区语义（和 WPF TextBox 一致）：
//   - 按下拖动选择，anchor_ 固定在按下点，caret_ 跟着鼠标走
//   - Shift + ←/→/Home/End 扩展选区；方向键移动光标并清空选区
//   - Ctrl+A 全选；输入字符 / Backspace / Delete 有选区时先删选区
#pragma once
#include "ui/element.h"
#include <functional>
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
    // ---- 多行 / 只读 / 密码 ----
    bool multiline = false;       // 多行输入：换行、自动折行、按内容长高
    bool readOnly = false;        // 只读：可选中复制，不接受编辑
    bool password = false;        // 密码：显示 ●（禁用复制/剪切）
    f32 maxHeight = kUndefined;   // 多行高度上限（<=0 不限）；超出后内部垂直滚动
    f32 padding = 8.0f;           // 多行内边距（上下）；左右沿用 kTextPadX
    // 光标色。原来是 caretColor(#E1E1E1 浅灰)，在 ChipBg(#EDEDED) 上差 12/255，光标看不见。
    // 光标必须和文字同色系（TextPrimary），否则浅色主题下等于没有。
    Color caretColor = theme::Tok(ThemeToken::TextPrimary);
    Color background = theme::Tok(ThemeToken::ChipBg);
    Color foreground = theme::Tok(ThemeToken::TextPrimary);
    // 校验错误文本。空 = 无错误。
    std::string errorText = "";
    // 多行输入：Ctrl+Enter 提交回调（聊天输入框的发消息快捷键；Enter 仍是换行）。
    // 回调前会先 Commit() + UpdateSourceAll()，文本已同步到模型。
    std::function<void()> onSubmit;
    TextBox();
    // ---- 选区（只读控件常规能力）----
    void SelectAll();                  // 全选（Ctrl+A 走的也是这条）
    bool HasSelectionPub() const;      // 有选区？（对外版，内部 HasSelection 是 private）
    std::string SelectedText() const;
    void Render(Painter& p) override;
    void CopyRuntimeStateFrom(const Element* src) override {
        // text 也搬：TypedText 场景下"用户正在编辑的内容"就是运行时状态。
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
    bool OnMouseWheel(Point p, i32 delta) override;
    void SetFocused(bool f) override;
    bool WantsHandCursor(Point p) const override;
    void OnPropertyChanged(const char* name) override;
    // 光标闪烁（WPF CaretBrush 行为）：聚焦且无选区时约 530ms 翻转一次显隐；
    // 获焦 / 移动光标 / 改文本 / 点选会把相位重置成"可见"起点（否则打字时光标可能恰好熄灭）。
    u64 CaretBlinkPhase() const override;   // 相位编号（≥1；不闪 = 0），宿主比对变化后重绘
    WP_OBJECT_BODY(TextBox)
    // ---- IME 组字 ----
    bool GetImeCaretRect(Rect& out) const override;
    void OnImeComposition(const std::wstring& pending, i32 caret) override;
    void OnImeResult(const std::wstring& accepted) override;
    void OnImeCancel() override;
protected:
    Size MeasureOverride(Size available) override;
private:
    Rect EditRect() const;     // 输入区（单行：caption 右侧 32 高；多行：整块 bounds）
    Rect ContentRect() const;  // 多行文本内容区的裁剪矩形（edit 内缩 padding）
    std::string MaskedText() const;         // password → 全 ●；否则原样
    size_t TextToDisp(size_t textByte) const;  // text 字节偏移 → 显示串字节偏移
    size_t DispToText(size_t dispByte) const;  // 显示串字节偏移 → text 字节偏移
    // 多行布局缓存（按 文本/宽度/字号 失效）
    std::shared_ptr<TextLayout> MultiLayout(f32 wrapW) const;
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
    void InsertText(const std::string& s); // 光标处插入（粘贴用）
    // ---- 单行光标定位（缓存每个码点边界的 x，避免拖动时 O(n²) 反复排版）----
    void EnsureCaretX() const;
    f32 XAtByte(size_t byteOffset) const;
    size_t HitTestCaret(Point p) const;        // 单行
    size_t HitTestCaretMulti(Point p) const;   // 多行（走 TextLayout 精确命中）
    std::string committed_; // 上次提交的值（Esc 还原 / 校验失败回退）
    size_t caret_ = 0;      // UTF-8 字节偏移，永远落在码点边界
    size_t anchor_ = 0;     // 选区锚点（拖动/Shift 扩展时保持不动）
    bool dragging_ = false; // 鼠标正在拖选
    // ---- IME 组字状态 ----
    std::string composition_;      // 当前组字串（UTF-8，内联绘制用）
    size_t compositionCaret_ = 0;  // 组字串内的光标（UTF-8 字节偏移）
    mutable std::vector<std::pair<size_t, f32>> caretX_; // (字节偏移, 相对文本起点的 x)
    mutable bool caretXDirty_ = true;
    // ---- 光标闪烁相位 ----
    static constexpr u64 kCaretBlinkMs = 530;   // 显/隐各 530ms（和 Windows 光标节奏一致）
    bool CaretOn() const;                // 当前相位光标该不该画（未聚焦/有选区 = 不画）
    void RestartCaretBlink() const;      // 相位重置为"可见"起点（mutable：Render/事件里都能调）
    mutable u64 caretBlinkT0_ = 0;       // 相位起点（GetTickCount64 毫秒）
    // ---- 多行状态 ----
    mutable std::shared_ptr<TextLayout> mline_;  // 多行布局（显示串）
    mutable std::string mlineSrc_;              // 布局对应的显示串
    mutable f32 mlineWrapW_ = -1.0f;
    mutable f32 mlineFont_ = -1.0f;
    f32 scrollY_ = 0.0f;   // 多行内部垂直滚动量（DIP）
    bool scrollToCaret_ = false;  // 光标动过 → 下次渲染让光标行可见（滚轮浏览不被拉回）
};
} // namespace wp
