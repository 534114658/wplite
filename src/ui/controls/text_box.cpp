#include "ui/controls/text_box.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <windows.h>
// windows.h 会把 DrawText 定义成 DrawTextW 宏，会污染 Painter::DrawText
#ifdef DrawText
#undef DrawText
#endif

#include "core/base.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace wp {

namespace {
constexpr f32 kRowHeight = 40.0f;
constexpr f32 kEditMinWidth = 130.0f;
constexpr f32 kEditMaxWidth = 190.0f;
constexpr f32 kTextPadX = 10.0f;

bool ShiftDown() { return (::GetKeyState(VK_SHIFT) & 0x8000) != 0; }
bool CtrlDown() { return (::GetKeyState(VK_CONTROL) & 0x8000) != 0; }

// 剪贴板：UTF-16 ↔ UTF-8。CF_UNICODETEXT 是系统统一格式，
// 从资源管理器复制路径、从浏览器复制文字都走它。
std::string ReadClipboardText() {
    if (!::OpenClipboard(nullptr)) return {};
    std::string out;
    if (HANDLE h = ::GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* w = static_cast<const wchar_t*>(::GlobalLock(h))) {
            out = ToUtf8(w);
            ::GlobalUnlock(h);
        }
    }
    ::CloseClipboard();
    return out;
}

void WriteClipboardText(const std::string& s) {
    if (s.empty()) return;
    const std::wstring w = ToWide(s);
    if (w.empty()) return;
    if (!::OpenClipboard(nullptr)) return;
    ::EmptyClipboard();
    const size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    if (HANDLE h = ::GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* dst = ::GlobalLock(h)) {
            std::memcpy(dst, w.c_str(), bytes);
            ::GlobalUnlock(h);
            // 成功时所有权交给系统，失败要自己释放，不然泄漏
            if (!::SetClipboardData(CF_UNICODETEXT, h)) ::GlobalFree(h);
        } else {
            ::GlobalFree(h);
        }
    }
    ::CloseClipboard();
}
} // namespace

TextBox::TextBox() {
    focusable = true;
    committed_ = text;
}

Rect TextBox::EditRect() const {
    // 编辑框高度不要超过控件高度（XML 可能给 height="28" 这种比默认 32 矮的）
    const f32 h = std::min(32.0f, absBounds.h > 0.0f ? absBounds.h : 32.0f);
    const f32 y = absBounds.y + (absBounds.h - h) * 0.5f;

    // 没有 caption：编辑框就是整个控件（纯输入框用法，比如"模型目录"这种长路径）
    // —— 之前这里无论有没有 caption 都按 absBounds.w*0.42 算并靠右放，
    //    导致 width="272" 的输入框只画出 130 宽还贴在右边，左边一大片空白。
    if (caption.empty()) {
        return Rect{ absBounds.x, y, absBounds.w, h };
    }

    // 有 caption：左标签 + 右编辑框（一行"标签 + 输入"的复合控件）
    const f32 w = std::clamp(absBounds.w * 0.42f, kEditMinWidth, kEditMaxWidth);
    return Rect{ absBounds.Right() - w, y, w, h };
}

Size TextBox::MeasureOverride(Size available) {
    return Size{ available.w > 0.0f ? available.w : 280.0f, kRowHeight };
}

bool TextBox::WantsHandCursor(Point) const { return true; }

void TextBox::MarkTextDirty() { caretXDirty_ = true; }

void TextBox::MoveCaretTo(size_t pos, bool extend) {
    caret_ = pos;
    if (!extend) anchor_ = pos; // 不带 Shift 的移动 = 清空选区
    InvalidateVisual();
}

bool TextBox::AcceptChar(u32 cp) const {
    if (!numeric) return cp >= 32 && cp != 127;
    if (cp >= '0' && cp <= '9') return true;
    if (cp == '.') return text.find('.') == std::string::npos; // 只允许一个小数点
    if (cp == '-' && SelStart() == 0 || cp == '-' && caret_ == 0) return true; // 负号只能在开头
    return false;
}

// 每个码点边界的 x 偏移，一次性算好缓存起来。
// 逐字符累加（而不是每步重新排版前缀）是 O(n)，拖动选择时才不会卡。
void TextBox::EnsureCaretX() const {
    if (!caretXDirty_) return;

    caretX_.clear();
    caretX_.emplace_back(0, 0.0f);

    f32 x = 0.0f;
    size_t i = 0;
    while (i < text.size()) {
        const size_t next = NextCodepoint(text, i);
        auto glyph = ui::MakeText(text.substr(i, next - i), fontSize, false, 0.0f);
        x += glyph ? glyph->GetSize().w : 0.0f;
        caretX_.emplace_back(next, x);
        i = next;
    }
    caretXDirty_ = false;
}

f32 TextBox::XAtByte(size_t byteOffset) const {
    EnsureCaretX();
    for (const auto& [off, x] : caretX_) {
        if (off == byteOffset) return x;
    }
    return caretX_.empty() ? 0.0f : caretX_.back().second;
}

// 屏幕 x → 最近的码点边界；越过两端时吸附到首/尾（方便拖出框外仍然选中）
size_t TextBox::HitTestCaret(Point p) const {
    EnsureCaretX();
    const Rect edit = EditRect();
    const f32 target = p.x - (edit.x + kTextPadX);

    if (caretX_.empty()) return 0;
    if (target <= 0.0f) return 0;
    if (target >= caretX_.back().second) return text.size();

    size_t best = 0;
    f32 bestDist = 1.0e9f;
    for (const auto& [off, x] : caretX_) {
        const f32 d = std::fabs(x - target);
        if (d < bestDist) {
            bestDist = d;
            best = off;
        }
    }
    return best;
}

void TextBox::DeleteSelection() {
    if (!HasSelection()) return;
    const size_t a = SelStart();
    const size_t b = SelEnd();
    text.erase(a, b - a);
    caret_ = a;
    anchor_ = a;
    MarkTextDirty();
    InvalidateVisual();
}

void TextBox::SetError(const std::string& msg) {
    if (errorText == msg) {
        InvalidateVisual();
        return;
    }
    errorText = msg;
    InvalidateVisual();
    OnPropertyChanged("errorText");  // 外部可绑它做提示（状态栏 / 日志）
}

void TextBox::Commit() {
    std::string next = text;

    if (numeric) {
        // 空串 / 只有符号 → 回退到上次有效值（这是"放弃输入"，不是错误）
        const bool blank = next.empty() || next == "-" || next == "." || next == "-.";
        if (blank) {
            next = committed_;
        } else {
            const f32 v = std::strtof(next.c_str(), nullptr);
            if (maximum > minimum && (v < minimum || v > maximum)) {
                // 越界：**不钳制、不回写**，只标错。
                // 静默钳制会让用户以为自己输的 999 被接受了（只是显示成 100），
                // 而模型里其实已经不是他输入的值 —— 那是最坏的一种"看起来没事"。
                char buf[160];
                std::snprintf(buf, sizeof(buf), "超出范围 %.*f ~ %.*f", static_cast<int>(decimals),
                              static_cast<double>(minimum), static_cast<int>(decimals),
                              static_cast<double>(maximum));
                SetError(buf);
                return;  // text 保持用户输入，committed_ 不动，模型不回写
            }

            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.*f", static_cast<int>(decimals), static_cast<double>(v));
            next = buf;
        }
    }

    SetError({});  // 校验通过，清掉错误态

    if (next != text) MarkTextDirty();
    text = next;
    caret_ = text.size();
    anchor_ = caret_;

    if (text != committed_) {
        committed_ = text;
        OnPropertyChanged("text"); // → 重绘 + 双向绑定回写
    } else {
        InvalidateVisual();
    }
}

void TextBox::OnPropertyChanged(const char* name) {
    Element::OnPropertyChanged(name);
    // 外部推送（绑定 / XML）到达时同步基线，否则 Esc 会还原成上一个用户输入
    if (name && std::string(name) == "text") {
        committed_ = text;
        caret_ = text.size();
        anchor_ = caret_;
        MarkTextDirty();
        // 外部推送意味着源已经改成了合法值（比如命令把值重置回范围里），
        // 之前那条"超出范围"提示已经过期，必须清掉 ——
        // 否则会出现"值已经是 10 了，旁边还挂着『超出范围 0~100』"这种自相矛盾的画面。
        // 只有 Commit() 里显式 SetError 才能设置错误，这里只负责清。
        if (!errorText.empty()) {
            errorText.clear();
            OnPropertyChanged("errorText");
            InvalidateVisual();
        }
    }
}

void TextBox::SetFocused(bool f) {
    if (!f && IsFocused()) {
        Commit();               // 失焦即提交，和 WPF 的 LostFocus 语义一致
        // UpdateSourceTrigger=LostFocus 的绑定在这里才真正回写：
        // Commit() 改了 text 只触发 OnTargetChanged，而那条路径对 LostFocus 是故意跳过的
        // （否则每敲一个字符就回写一次，等于没有 LostFocus 语义）。
        UpdateSourceAll();
        anchor_ = caret_;       // 顺手清掉选区高亮
        dragging_ = false;
    }
    Element::SetFocused(f);
}

bool TextBox::OnMouseDown(Point p) {
    const Rect edit = EditRect();
    if (!edit.Contains(p)) {
        // 点标签区：光标放末尾（并清选区），但仍然接收焦点
        caret_ = text.size();
        anchor_ = caret_;
        dragging_ = false;
        InvalidateVisual();
        return true;
    }

    const size_t pos = HitTestCaret(p);
    caret_ = pos;
    anchor_ = pos;      // 按下即建立锚点，后续 NeedMove 拖动时会拉开选区
    dragging_ = true;
    InvalidateVisual();
    return true;
}

void TextBox::OnMouseMove(Point p, bool dragging) {
    if (!dragging_ || !dragging) return;
    if (!IsFocused()) return;

    const size_t pos = HitTestCaret(p);
    if (pos == caret_) return;
    caret_ = pos; // anchor_ 不动 → 选区 = [caret_, anchor_)
    InvalidateVisual();
}

void TextBox::OnMouseUp(Point) {
    dragging_ = false;
    InvalidateVisual();
}

void TextBox::SelectAll() {
    anchor_ = 0;
    caret_ = text.size();
    InvalidateVisual();
}

bool TextBox::HasSelectionPub() const { return HasSelection(); }

std::string TextBox::SelectedText() const {
    if (!HasSelection()) return {};
    const size_t a = SelStart();
    const size_t b = SelEnd();
    return text.substr(a, b - a);
}

bool TextBox::OnChar(u32 cp) {
    if (cp < 32) return false; // 控制字符走 OnKeyDown
    // IME 组字进行中：字符归 OnImeComposition 管。
    // 这里再插一遍就会出现"首字母同时在 text 里和组字串里"，
    // 表现是原文被挤开一位、组字串少了首字母 —— 正是实测到的 ceshi → eshi。
    if (!composition_.empty()) return true;
    if (!AcceptChar(cp)) return true;

    DeleteSelection(); // 有选区时输入即替换

    const std::string ins = ui::Utf8FromCodepoint(cp);
    text.insert(caret_, ins);
    caret_ += ins.size();
    anchor_ = caret_;
    MarkTextDirty();
    InvalidateVisual();
    return true;
}

bool TextBox::OnKeyDown(i32 vk) {
    const bool shift = ShiftDown();

    switch (vk) {
    case VK_BACK:
        if (HasSelection()) {
            DeleteSelection();
        } else if (caret_ > 0) {
            const size_t prev = PrevCodepoint(text, caret_);
            text.erase(prev, caret_ - prev);
            caret_ = prev;
            anchor_ = prev;
            MarkTextDirty();
            InvalidateVisual();
        }
        return true;

    case VK_DELETE:
        if (HasSelection()) {
            DeleteSelection();
        } else if (caret_ < text.size()) {
            const size_t next = NextCodepoint(text, caret_);
            text.erase(caret_, next - caret_);
            MarkTextDirty();
            InvalidateVisual();
        }
        return true;

    case VK_LEFT:
        if (HasSelection() && !shift) {
            MoveCaretTo(SelStart(), false); // 有选区时左移 = 跳到选区头并清空
        } else {
            MoveCaretTo(PrevCodepoint(text, caret_), shift);
        }
        return true;

    case VK_RIGHT:
        if (HasSelection() && !shift) {
            MoveCaretTo(SelEnd(), false);
        } else {
            MoveCaretTo(NextCodepoint(text, caret_), shift);
        }
        return true;

    case VK_HOME:
        MoveCaretTo(0, shift);
        return true;

    case VK_END:
        MoveCaretTo(text.size(), shift);
        return true;

    case VK_RETURN:
        Commit();
        return true;

    case VK_ESCAPE:
        if (HasSelection()) { // Esc 先取消选区，再按一次才还原
            anchor_ = caret_;
            InvalidateVisual();
            return true;
        }
        if (text != committed_) MarkTextDirty();
        text = committed_;
        caret_ = text.size();
        anchor_ = caret_;
        InvalidateVisual();
        return true;

    default:
        break;
    }

    if (vk == 'A' && CtrlDown()) { // Ctrl+A 全选
        anchor_ = 0;
        caret_ = text.size();
        InvalidateVisual();
        return true;
    }
    if (vk == 'C' && CtrlDown()) { // Ctrl+C 复制选区
        if (!HasSelection()) return true; // 吞掉按键，避免落到别的处理
        const size_t a = SelStart(), b = SelEnd();
        WriteClipboardText(text.substr(a, b - a));
        return true;
    }
    if (vk == 'X' && CtrlDown()) { // Ctrl+X 剪切
        if (!HasSelection()) return true;
        const size_t a = SelStart(), b = SelEnd();
        WriteClipboardText(text.substr(a, b - a));
        DeleteSelection();
        InvalidateMeasure();
        return true;
    }
    if (vk == 'V' && CtrlDown()) { // Ctrl+V 粘贴
        InsertText(ReadClipboardText());
        return true;
    }
    return false;
}

// 在光标处插入文本（有选区则先删）。单行控件：换行/控制字符一律过滤，
// 从资源管理器复制一个多行内容粘贴进来也不会把单行框撑坏。
void TextBox::InsertText(const std::string& s) {
    if (s.empty()) return;
    std::string clean;
    clean.reserve(s.size());
    for (char c : s) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (c == '\r' || c == '\n') continue; // 单行：换行变成直接拼接
        if (uc < 0x20) continue;              // 其它控制字符丢弃
        clean.push_back(c);
    }
    if (clean.empty()) return;

    if (HasSelection()) DeleteSelection();
    text.insert(caret_, clean);
    caret_ += clean.size();
    anchor_ = caret_;
    MarkTextDirty();
    InvalidateVisual();
    InvalidateMeasure(); // 文本长度变了，宽度可能影响布局
}

void TextBox::Render(Painter& p) {
    const Rect edit = EditRect();
    // 只在有 caption 时画左侧标签（无 caption 时 edit 已占满整个宽度，没有标签区）
    if (!caption.empty()) {
        auto cap = ui::MakeText(caption, 13.0f, false, 0.0f);
        const f32 capW = std::max(10.0f, edit.x - absBounds.x - 12.0f);
        p.DrawText(*cap, Rect{ absBounds.x, absBounds.y, capW, absBounds.h }, theme::Tok(ThemeToken::TextSecondary),
                   HAlign::Left, VAlign::Middle);
    }

    p.FillRoundRect(edit, 6.0f, background);
    // 边框：聚焦**不变色**，只加粗。
    // 原来聚焦用 caretColor(#E1E1E1) 比未聚焦的 CardBorder(#A0A0A0) 更浅 —— 越聚焦越看不见。
    // caretColor 的语义是"光标色"，不该拿来画边框。
    // 错误态优先于聚焦态：出错时用户最需要看到的是"这里有问题"，不是"这里被选中了"
    const bool hasErr = !errorText.empty();
    p.StrokeRoundRect(edit, 6.0f, hasErr ? theme::Tok(ThemeToken::Danger) : theme::Tok(ThemeToken::CardBorder),
                      (hasErr || IsFocused()) ? 1.5f : 1.0f);

    const bool showPlaceholder = text.empty() && !placeholder.empty();

    EnsureCaretX();

    // 文本超出可视宽度时，按光标位置左移（简易横向滚动）
    const f32 avail = edit.w - kTextPadX * 2.0f;
    const f32 caretOffset = XAtByte(caret_);
    f32 shift = 0.0f;
    if (caretOffset > avail) shift = avail - caretOffset;

    p.PushClip(Rect{ edit.x + kTextPadX, edit.y, avail, edit.h });

    // 选区底色（画在文字下面）。
    // 用 SelectionBg 而不是 caretColor + 半透明：caretColor 是浅灰（#E1E1E1），
    // 乘 0.55 叠在 ChipBg(#EDEDED) 上只剩 #E5E5E5 —— 和背景差 8/255，拖选时看起来没反应。
    if (HasSelection() && !showPlaceholder) {
        const f32 x1 = XAtByte(SelStart()) + shift;
        const f32 x2 = XAtByte(SelEnd()) + shift;
        p.FillRect(Rect{ edit.x + kTextPadX + x1, edit.y + 4.0f, std::max(1.0f, x2 - x1), edit.h - 8.0f },
                   theme::Tok(ThemeToken::SelectionBg));
    }

    auto layout = ui::MakeText(showPlaceholder ? placeholder : text, fontSize, false, 0.0f);
    p.DrawText(*layout, Rect{ edit.x + kTextPadX + shift, edit.y, 4000.0f, edit.h },
               showPlaceholder ? theme::Tok(ThemeToken::TextMuted) : foreground, HAlign::Left, VAlign::Middle);

    // 组字进行中：文本要分两段画，光标后的内容右移让位给组字串。
    // 原来把 text 整串一次画完、组字串又叠在光标处，结果组字串和光标后的字互相压住
    // （实测「可输入任意文|本」打 ceshi，c 和「本」重叠成一片，看起来像首字母丢了）。
    if (IsFocused() && !composition_.empty() && !showPlaceholder) {
        const std::string before = text.substr(0, caret_);
        const std::string after = text.substr(caret_);
        const f32 x0 = edit.x + kTextPadX + shift;

        f32 beforeW = 0.0f;
        if (!before.empty()) {
            if (auto beforeLayout = ui::MakeText(before, fontSize, false, 0.0f)) {
                beforeW = beforeLayout->GetSize().w;
                p.DrawText(*beforeLayout, Rect{ x0, edit.y, 4000.0f, edit.h }, foreground, HAlign::Left,
                           VAlign::Middle);
            }
        }

        f32 compW = 0.0f;
        if (auto compLayout = ui::MakeText(composition_, fontSize, false, 0.0f)) {
            compW = compLayout->GetSize().w;
            const f32 cx = x0 + beforeW;
            p.DrawText(*compLayout, Rect{ cx, edit.y, 4000.0f, edit.h }, foreground, HAlign::Left,
                       VAlign::Middle);
            p.StrokeLine(Point{ cx, edit.y + edit.h - 6.0f }, Point{ cx + compW, edit.y + edit.h - 6.0f },
                         foreground, 1.0f);
        }

        if (!after.empty()) {
            if (auto afterLayout = ui::MakeText(after, fontSize, false, 0.0f)) {
                p.DrawText(*afterLayout, Rect{ x0 + beforeW + compW, edit.y, 4000.0f, edit.h }, foreground,
                           HAlign::Left, VAlign::Middle);
            }
        }

        // 组字期间光标跟着组字串末尾走（系统输入法的行为）
        const f32 caretX = x0 + beforeW + compW;
        p.StrokeLine(Point{ caretX, edit.y + 7.0f }, Point{ caretX, edit.y + edit.h - 7.0f }, caretColor, 1.6f);
        p.PopClip();
        return;
    }

    // 光标：有选区时不画（和 Windows 一致，避免光标闪在选区里）
    if (IsFocused() && !HasSelection()) {
        const f32 cx = edit.x + kTextPadX + caretOffset + shift;
        p.StrokeLine(Point{ cx, edit.y + 7.0f }, Point{ cx, edit.y + edit.h - 7.0f }, caretColor, 1.6f);
    }
    p.PopClip();

    // 错误提示：画在输入框右端（框内，右对齐）。不占布局空间 ——
    // 让错误文本参与测量会导致"一出错整个面板的布局就跳一下"，比不显示还烦。
    if (!errorText.empty()) {
        if (auto errLayout = ui::MakeText(errorText, fontSize - 1.5f, false, 0.0f)) {
            const f32 ew = errLayout->GetSize().w;
            const f32 ex = edit.x + edit.w - ew - kTextPadX;
            if (ex > edit.x + kTextPadX) {  // 放得下才画，否则宁可不画也不糊成一团
                p.DrawText(*errLayout, Rect{ ex, edit.y, ew + 2.0f, edit.h }, theme::Tok(ThemeToken::Danger),
                           HAlign::Left, VAlign::Middle);
            }
        }
    }
}

// ---------------- IME 组字 ----------------
// 分工：这里只管"组字串画在哪、上屏插到哪"，跟 IMM32 打交道的是 window.cpp。
// 组字串不写进 text —— 用户在输入法里按 Esc 就该什么都不留，
// 混进 text 就得靠"记住原值再还原"，那是自找麻烦。

bool TextBox::GetImeCaretRect(Rect& out) const {
    if (!IsFocused() || !visible) return false;
    const Rect edit = EditRect();
    EnsureCaretX();
    // 插入点放在文本光标右侧；宽度给 1.5px 只是为了有个矩形，候选窗只用左上角
    out = Rect{ edit.x + kTextPadX + XAtByte(caret_), edit.y + 5.0f, 1.5f, edit.h - 10.0f };
    return true;
}

void TextBox::OnImeComposition(const std::wstring& pending, i32 caret) {
    composition_ = ToUtf8(pending);
    // caret 是宽字符下标 → 换算成 UTF-8 字节偏移
    const size_t wideLimit = (caret > 0) ? static_cast<size_t>(caret) : 0;
    const std::wstring prefix = pending.substr(0, std::min(wideLimit, pending.size()));
    compositionCaret_ = ToUtf8(prefix).size();
    InvalidateVisual();
}

void TextBox::OnImeResult(const std::wstring& accepted) {
    composition_.clear();
    compositionCaret_ = 0;
    if (!accepted.empty()) InsertText(ToUtf8(accepted));
    InvalidateVisual();
}

void TextBox::OnImeCancel() {
    composition_.clear();
    compositionCaret_ = 0;
    InvalidateVisual();
}

WP_TYPE_BEGIN(TextBox, "TextBox", Element)
    WP_PROP(ti, TextBox, "caption", caption, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBox, "text", text, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBox, "placeholder", placeholder, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBox, "numeric", numeric, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBox, "minimum", minimum, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBox, "maximum", maximum, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBox, "decimals", decimals, wp::Value::From(i32{ 2 }), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBox, "fontSize", fontSize, wp::Value::From(13.0f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, TextBox, "caretColor", caretColor, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, TextBox, "background", background, ThemeToken::ChipBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, TextBox, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp