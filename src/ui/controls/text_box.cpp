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
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace wp {

namespace {
constexpr f32 kRowHeight = 40.0f;
constexpr f32 kEditMinWidth = 130.0f;
constexpr f32 kEditMaxWidth = 190.0f;
constexpr f32 kTextPadX = 10.0f;
constexpr f32 kSingleBoxH = 32.0f;   // 单行编辑框固定高度
constexpr f32 kScrollbarW = 6.0f;    // 多行内部滚动条宽度
const char* const kMaskGlyph = "\xE2\x97\x8F";  // ● (3 字节 UTF-8)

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

// 输入区矩形。单行：居中 32 高（有 caption 时占右侧 42%）；多行：撑满整个控件高度。
Rect TextBox::EditRect() const {
    const f32 capW = std::clamp(absBounds.w * 0.42f, kEditMinWidth, kEditMaxWidth);
    if (multiline) {
        if (caption.empty()) return absBounds;
        return Rect{ absBounds.Right() - capW, absBounds.y, capW, absBounds.h };
    }
    // 单行编辑框高度不要超过控件高度（XML 可能给 height="28" 这种比默认 32 矮的）
    const f32 h = std::min(kSingleBoxH, absBounds.h > 0.0f ? absBounds.h : kSingleBoxH);
    const f32 y = absBounds.y + (absBounds.h - h) * 0.5f;
    // 没有 caption：编辑框就是整个控件
    if (caption.empty()) return Rect{ absBounds.x, y, absBounds.w, h };
    return Rect{ absBounds.Right() - capW, y, capW, h };
}

// 多行文本内容区（edit 内缩 padding），也是绘制/命中的裁剪矩形
Rect TextBox::ContentRect() const {
    const Rect edit = EditRect();
    return Rect{ edit.x + kTextPadX, edit.y + padding, std::max(10.0f, edit.w - kTextPadX * 2.0f),
                 std::max(4.0f, edit.h - padding * 2.0f) };
}

// ---------------- 密码遮罩（显示域 ↔ 文本域） ----------------
// 显示域：password 时每个码点换成 ●（固定 3 字节）；否则与 text 同构（映射是恒等）。
std::string TextBox::MaskedText() const {
    if (!password) return text;
    std::string out;
    out.reserve(text.size() + text.size() / 2);
    size_t i = 0;
    while (i < text.size()) {
        i = NextCodepoint(text, i);
        out += kMaskGlyph;
    }
    return out;
}

size_t TextBox::TextToDisp(size_t textByte) const {
    if (!password) return std::min(textByte, text.size());
    size_t i = 0;
    size_t ord = 0;
    while (i < text.size() && i < textByte) {
        i = NextCodepoint(text, i);
        ++ord;
    }
    return ord * 3;
}

size_t TextBox::DispToText(size_t dispByte) const {
    if (!password) return std::min(dispByte, text.size());
    const size_t ord = dispByte / 3;
    size_t i = 0;
    for (size_t k = 0; k < ord && i < text.size(); ++k) i = NextCodepoint(text, i);
    return i;
}

std::shared_ptr<TextLayout> TextBox::MultiLayout(f32 wrapW) const {
    const std::string disp = MaskedText();
    if (!mline_ || mlineSrc_ != disp || mlineWrapW_ != wrapW || mlineFont_ != fontSize) {
        mline_ = ui::MakeText(disp, fontSize, false, std::max(10.0f, wrapW));
        mlineSrc_ = disp;
        mlineWrapW_ = wrapW;
        mlineFont_ = fontSize;
    }
    return mline_;
}

Size TextBox::MeasureOverride(Size available) {
    if (!multiline) {
        return Size{ available.w > 0.0f ? available.w : 280.0f, kRowHeight };
    }
    const f32 w = available.w > 0.0f ? available.w : 280.0f;
    const f32 editW = caption.empty() ? w : std::clamp(w * 0.42f, kEditMinWidth, kEditMaxWidth);
    const f32 wrapW = std::max(10.0f, editW - kTextPadX * 2.0f);
    auto lay = MultiLayout(wrapW);
    const f32 th = lay ? lay->GetSize().h : fontSize * 1.45f;
    f32 h = std::max(kRowHeight, th + padding * 2.0f);
    if (maxHeight > 0.0f && h > maxHeight) h = maxHeight;
    return Size{ w, h };
}

bool TextBox::WantsHandCursor(Point) const { return true; }

void TextBox::MarkTextDirty() {
    caretXDirty_ = true;
    mline_.reset();          // 多行布局缓存失效（下次 MultiLayout 按新文本重建）
    mlineWrapW_ = -1.0f;
    RestartCaretBlink();     // 文本变了：光标立刻回到"可见"相位
}

// ---------------- 光标闪烁 ----------------
// 相位从 caretBlinkT0_ 起每 kCaretBlinkMs 翻转一次。重置时机：获焦 / 移动光标 /
// 改文本 / 点选 —— 操作后立刻能看到光标（否则打字时光标可能恰好处于熄灭相位）。
void TextBox::RestartCaretBlink() const { caretBlinkT0_ = ::GetTickCount64(); }

bool TextBox::CaretOn() const {
    if (!IsFocused() || HasSelection()) return false;
    return ((::GetTickCount64() - caretBlinkT0_) / kCaretBlinkMs) % 2u == 0u;
}

u64 TextBox::CaretBlinkPhase() const {
    if (!IsFocused() || HasSelection()) return 0;   // 不闪烁
    // +1：相位从 1 起，跟"不闪 = 0"区分开（否则刚获焦时 0→0 不触发重绘）
    return ((::GetTickCount64() - caretBlinkT0_) / kCaretBlinkMs) + 1u;
}

void TextBox::MoveCaretTo(size_t pos, bool extend) {
    caret_ = pos;
    if (!extend) anchor_ = pos; // 不带 Shift 的移动 = 清空选区
    scrollToCaret_ = true;
    RestartCaretBlink();
    InvalidateVisual();
}

bool TextBox::AcceptChar(u32 cp) const {
    if (!numeric) return cp >= 32 && cp != 127;
    if (cp >= '0' && cp <= '9') return true;
    if (cp == '.') return text.find('.') == std::string::npos; // 只允许一个小数点
    if (cp == '-' && SelStart() == 0 || cp == '-' && caret_ == 0) return true; // 负号只能在开头
    return false;
}

// ---------------- 单行光标 x 缓存 ----------------
// 每个码点边界的 x 偏移，一次性算好缓存起来。
// 宽度必须按"屏上实际画出来的字形"量：password 模式每个码点画的是遮罩字符 ●（kMaskGlyph），
// 不是原文码点的字形。早期版本用 text 的原文测宽 → 光标/选区/点击命中全比 ● 串窄，
// 实测 3 个字符的密码框光标压在第三个 ● 上，点击定位也偏。
void TextBox::EnsureCaretX() const {
    if (!caretXDirty_) return;

    caretX_.clear();
    caretX_.emplace_back(0, 0.0f);

    f32 x = 0.0f;
    size_t i = 0;
    f32 maskW = -1.0f;   // 遮罩字形宽度（同一次缓存里只量一次；所有码点都是同一个 ●）
    while (i < text.size()) {
        const size_t next = NextCodepoint(text, i);
        f32 adv = 0.0f;
        if (password) {
            if (maskW < 0.0f) {
                auto glyph = ui::MakeText(kMaskGlyph, fontSize, false, 0.0f);
                maskW = glyph ? glyph->GetSize().w : 0.0f;
            }
            adv = maskW;
        } else {
            auto glyph = ui::MakeText(text.substr(i, next - i), fontSize, false, 0.0f);
            adv = glyph ? glyph->GetSize().w : 0.0f;
        }
        x += adv;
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

// 单行：屏幕 x → 最近的码点边界；越过两端时吸附到首/尾（方便拖出框外仍然选中）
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

// 多行：走 TextLayout::HitTestPoint 精确命中（y 参与定行），x/y 转成内容坐标并加回滚动量
size_t TextBox::HitTestCaretMulti(Point p) const {
    const Rect cr = ContentRect();
    const std::string disp = MaskedText();
    auto lay = MultiLayout(cr.w);
    if (!lay) return 0;
    const f32 lx = p.x - cr.x;
    const f32 ly = p.y - cr.y + scrollY_;
    const auto hit = lay->HitTestPoint(lx, std::max(0.0f, ly));
    size_t dispIdx = hit.index > 0 ? static_cast<size_t>(hit.index) : 0;
    if (dispIdx > disp.size()) dispIdx = disp.size();
    return std::min(text.size(), DispToText(dispIdx));
}

void TextBox::DeleteSelection() {
    if (!HasSelection()) return;
    const size_t a = SelStart();
    const size_t b = SelEnd();
    text.erase(a, b - a);
    caret_ = a;
    anchor_ = a;
    scrollToCaret_ = true;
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

    const bool changed = next != text;
    if (changed) MarkTextDirty();
    text = next;
    if (changed || numeric) {
        // 单行 / 数值规范化后光标回到末尾（历史行为）；多行文本没被改写时保留用户的光标与选区
        caret_ = text.size();
        anchor_ = caret_;
        RestartCaretBlink();
    }
    scrollToCaret_ = true;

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
        scrollToCaret_ = true;
        // 外部推送意味着源已经改成了合法值，之前那条"超出范围"提示已经过期，必须清掉
        if (!errorText.empty()) {
            errorText.clear();
            OnPropertyChanged("errorText");
            InvalidateVisual();
        }
        return;
    }
    // 影响绘制字形宽度 / 遮罩形态的属性：单行光标 x 缓存放掉（字形不同宽度就不同）
    if (name && (std::string(name) == "password" || std::string(name) == "fontSize")) {
        MarkTextDirty();
        InvalidateVisual();
    }
}

void TextBox::SetFocused(bool f) {
    if (!f && IsFocused()) {
        Commit();               // 失焦即提交，和 WPF 的 LostFocus 语义一致
        UpdateSourceAll();
        anchor_ = caret_;       // 顺手清掉选区高亮
        dragging_ = false;
    }
    Element::SetFocused(f);
    if (f) RestartCaretBlink();   // 获焦：光标从"可见"相位开始闪
}

bool TextBox::OnMouseDown(Point p) {
    const Rect edit = EditRect();
    if (multiline) {
        if (!edit.Contains(p)) return true;
        const size_t pos = HitTestCaretMulti(p);
        caret_ = pos;
        anchor_ = pos;
        dragging_ = true;
        scrollToCaret_ = true;
        RestartCaretBlink();
        InvalidateVisual();
        return true;
    }
    if (!edit.Contains(p)) {
        // 点标签区：光标放末尾（并清选区），但仍然接收焦点
        caret_ = text.size();
        anchor_ = caret_;
        dragging_ = false;
        RestartCaretBlink();
        InvalidateVisual();
        return true;
    }

    const size_t pos = HitTestCaret(p);
    caret_ = pos;
    anchor_ = pos;      // 按下即建立锚点，后续拖动时会拉开选区
    dragging_ = true;
    RestartCaretBlink();
    InvalidateVisual();
    return true;
}

void TextBox::OnMouseMove(Point p, bool dragging) {
    if (!dragging_ || !dragging) return;
    if (!IsFocused()) return;

    const size_t pos = multiline ? HitTestCaretMulti(p) : HitTestCaret(p);
    if (pos == caret_) return;
    caret_ = pos; // anchor_ 不动 → 选区 = [caret_, anchor_)
    scrollToCaret_ = true;
    RestartCaretBlink();
    InvalidateVisual();
}

void TextBox::OnMouseUp(Point) {
    dragging_ = false;
    InvalidateVisual();
}

bool TextBox::OnMouseWheel(Point, i32 delta) {
    if (!multiline) return false;   // 单行没有内部滚动，返回 false 让外层 ScrollViewer 接走
    const Rect cr = ContentRect();
    auto lay = MultiLayout(cr.w);
    if (!lay) return false;
    const f32 maxScroll = std::max(0.0f, lay->GetSize().h - cr.h);
    if (maxScroll <= 0.0f) return false;  // 没有溢出：不消费，滚轮穿透给外层（WPF 的滚轮穿透语义）
    scrollY_ = std::clamp(scrollY_ - static_cast<f32>(delta) / 120.0f * 48.0f, 0.0f, maxScroll);
    InvalidateVisual();
    return true;
}

void TextBox::SelectAll() {
    anchor_ = 0;
    caret_ = text.size();
    scrollToCaret_ = true;
    RestartCaretBlink();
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
    if (readOnly) return true;               // 只读：吃掉字符，不改文本
    if (cp == '\r' || cp == '\n') {          // 某些输入法把回车送成 WM_CHAR
        if (multiline) {
            DeleteSelection();
            text.insert(caret_, "\n");
            caret_ += 1;
            anchor_ = caret_;
            scrollToCaret_ = true;
            MarkTextDirty();
            InvalidateVisual();
            InvalidateMeasure();
        }
        return true;
    }
    if (cp < 32) return false; // 控制字符走 OnKeyDown
    // IME 组字进行中：字符归 OnImeComposition 管。
    if (!composition_.empty()) return true;
    if (!AcceptChar(cp)) return true;

    DeleteSelection(); // 有选区时输入即替换

    const std::string ins = ui::Utf8FromCodepoint(cp);
    text.insert(caret_, ins);
    caret_ += ins.size();
    anchor_ = caret_;
    scrollToCaret_ = true;
    MarkTextDirty();
    InvalidateVisual();
    if (multiline) InvalidateMeasure(); // 多行：行数/高度可能变了
    return true;
}

bool TextBox::OnKeyDown(i32 vk) {
    const bool shift = ShiftDown();
    const bool ctrl = CtrlDown();

    // ---- 多行垂直导航（上下/翻页）：横向保持当前列（WPF 语义），越界去文档首/尾 ----
    auto moveVertical = [&](i32 dir, bool page) {
        const Rect cr = ContentRect();
        const std::string disp = MaskedText();
        auto lay = MultiLayout(cr.w);
        if (!lay) return;
        const size_t dispCaret = std::min(TextToDisp(caret_), disp.size());
        const auto cur = lay->PosOfIndex(static_cast<i32>(dispCaret));
        const f32 lineH = cur.height > 0.0f ? cur.height : fontSize * 1.45f;
        const f32 total = lay->GetSize().h;
        f32 targetTop = cur.y + static_cast<f32>(dir) * lineH;
        if (page) {
            const f32 perPage = std::max(1.0f, std::floor(cr.h / lineH) - 1.0f);
            targetTop = cur.y + static_cast<f32>(dir) * lineH * perPage;
        }
        if (targetTop < 0.0f) {
            MoveCaretTo(0, shift);
            return;
        }
        if (targetTop >= total) {
            MoveCaretTo(text.size(), shift);
            return;
        }
        const auto hit = lay->HitTestPoint(cur.x, targetTop + lineH * 0.5f);
        size_t dispIdx = hit.index > 0 ? static_cast<size_t>(hit.index) : 0;
        if (dispIdx > disp.size()) dispIdx = disp.size();
        MoveCaretTo(std::min(text.size(), DispToText(dispIdx)), shift);
    };

    // ---- 多行 Home/End：当前行行首/行尾（行尾不含换行符）----
    auto lineBounds = [&](size_t& outStart, size_t& outEnd) {
        outStart = 0;
        outEnd = text.size();
        const Rect cr = ContentRect();
        const std::string disp = MaskedText();
        auto lay = MultiLayout(cr.w);
        if (!lay) return;
        const i32 dispCaret = static_cast<i32>(std::min(TextToDisp(caret_), disp.size()));
        const i32 n = std::max(1, lay->LineCount());
        TextLayout::Line curLine = lay->LineAt(0);
        for (i32 i = 0; i < n; ++i) {
            const auto l = lay->LineAt(i);
            curLine = l;
            if (dispCaret <= l.end) break;
        }
        i32 ls = curLine.start;
        i32 le = curLine.end;
        if (le > ls) {
            // 行尾若含换行符（'\n'），End 退到换行符前
            i32 k = le - 1;
            if (k >= 0 && k < static_cast<i32>(disp.size()) && disp[static_cast<size_t>(k)] == '\n') le = k;
        }
        outStart = std::min(text.size(), DispToText(static_cast<size_t>(std::max(0, ls))));
        outEnd = std::min(text.size(), DispToText(static_cast<size_t>(std::max(0, le))));
    };

    switch (vk) {
    case VK_BACK:
        if (readOnly) return true;
        if (HasSelection()) {
            DeleteSelection();
        } else if (caret_ > 0) {
            const size_t prev = PrevCodepoint(text, caret_);
            text.erase(prev, caret_ - prev);
            caret_ = prev;
            anchor_ = prev;
            scrollToCaret_ = true;
            MarkTextDirty();
            InvalidateVisual();
            if (multiline) InvalidateMeasure();
        }
        return true;

    case VK_DELETE:
        if (readOnly) return true;
        if (HasSelection()) {
            DeleteSelection();
        } else if (caret_ < text.size()) {
            const size_t next = NextCodepoint(text, caret_);
            text.erase(caret_, next - caret_);
            MarkTextDirty();
            InvalidateVisual();
            if (multiline) InvalidateMeasure();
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

    case VK_UP:
        if (multiline) {
            moveVertical(-1, false);
            return true;
        }
        break;

    case VK_DOWN:
        if (multiline) {
            moveVertical(+1, false);
            return true;
        }
        break;

    case VK_PRIOR: // PageUp
        if (multiline) {
            moveVertical(-1, true);
            return true;
        }
        break;

    case VK_NEXT: // PageDown
        if (multiline) {
            moveVertical(+1, true);
            return true;
        }
        break;

    case VK_HOME:
        if (multiline) {
            if (ctrl) {
                MoveCaretTo(0, shift);
            } else {
                size_t s = 0, e = 0;
                lineBounds(s, e);
                MoveCaretTo(s, shift);
            }
            return true;
        }
        MoveCaretTo(0, shift);
        return true;

    case VK_END:
        if (multiline) {
            if (ctrl) {
                MoveCaretTo(text.size(), shift);
            } else {
                size_t s = 0, e = 0;
                lineBounds(s, e);
                MoveCaretTo(e, shift);
            }
            return true;
        }
        MoveCaretTo(text.size(), shift);
        return true;

    case VK_RETURN:
        if (multiline) {
            if (ctrl) {
                // Ctrl+Enter = 提交（聊天输入框的通用快捷键）；Enter 仍是换行
                Commit();
                UpdateSourceAll();
                if (onSubmit) {
                    auto cb = onSubmit;   // 回调里可能清空/重建输入区
                    cb();
                }
                return true;
            }
            if (!readOnly) {
                DeleteSelection();
                text.insert(caret_, "\n");
                caret_ += 1;
                anchor_ = caret_;
                scrollToCaret_ = true;
                MarkTextDirty();
                InvalidateVisual();
                InvalidateMeasure();
            }
            return true;
        }
        Commit();
        return true;

    case VK_ESCAPE:
        if (multiline) {
            // 多行不做"Esc 还原"（输入区语义）；有选区先取消选区
            if (HasSelection()) {
                anchor_ = caret_;
                InvalidateVisual();
                return true;
            }
            return false;
        }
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

    if (vk == 'A' && ctrl) { // Ctrl+A 全选
        anchor_ = 0;
        caret_ = text.size();
        scrollToCaret_ = true;
        InvalidateVisual();
        return true;
    }
    if (vk == 'C' && ctrl) { // Ctrl+C 复制选区（密码模式禁止复制，与 WPF PasswordBox 一致）
        if (password || !HasSelection()) return true;
        const size_t a = SelStart(), b = SelEnd();
        WriteClipboardText(text.substr(a, b - a));
        return true;
    }
    if (vk == 'X' && ctrl) { // Ctrl+X 剪切
        if (password || readOnly || !HasSelection()) return true;
        const size_t a = SelStart(), b = SelEnd();
        WriteClipboardText(text.substr(a, b - a));
        DeleteSelection();
        InvalidateMeasure();
        return true;
    }
    if (vk == 'V' && ctrl) { // Ctrl+V 粘贴
        if (readOnly) return true;
        InsertText(ReadClipboardText());
        return true;
    }
    return false;
}

// 在光标处插入文本（有选区则先删）。
// 单行：换行/控制字符一律过滤；多行：换行统一成 '\n' 保留。
void TextBox::InsertText(const std::string& s) {
    if (s.empty() || readOnly) return;
    std::string clean;
    clean.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char uc = static_cast<unsigned char>(s[i]);
        if (s[i] == '\r') {
            if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
            if (multiline) clean.push_back('\n');
            ++i;
            continue;
        }
        if (s[i] == '\n') {
            if (multiline) clean.push_back('\n');
            ++i;
            continue;
        }
        if (uc < 0x20) { // 其它控制字符丢弃（多字节 UTF-8 的续字节 >= 0x80，不会误伤）
            ++i;
            continue;
        }
        clean.push_back(s[i]);
        ++i;
    }
    if (clean.empty()) return;

    if (HasSelection()) DeleteSelection();
    text.insert(caret_, clean);
    caret_ += clean.size();
    anchor_ = caret_;
    scrollToCaret_ = true;
    MarkTextDirty();
    InvalidateVisual();
    InvalidateMeasure(); // 文本长度变了，宽度/高度可能影响布局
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
    // 边框：聚焦**不变色**，只加粗。错误态优先于聚焦态。
    const bool hasErr = !errorText.empty();
    p.StrokeRoundRect(edit, 6.0f, hasErr ? theme::Tok(ThemeToken::Danger) : theme::Tok(ThemeToken::CardBorder),
                      (hasErr || IsFocused()) ? 1.5f : 1.0f);

    const bool showPlaceholder = text.empty() && !placeholder.empty();

    // ================= 多行：折行布局 + 按行选区 + 内部滚动 =================
    if (multiline) {
        const Rect cr = ContentRect();
        const std::string disp = MaskedText();
        auto lay = MultiLayout(cr.w);
        const f32 totalH = lay ? lay->GetSize().h : 0.0f;
        const f32 maxScroll = std::max(0.0f, totalH - cr.h);

        // 光标在显示域的位置（组字期间跟到组字串尾）
        size_t dispCaretPos = std::min(TextToDisp(caret_), disp.size());
        if (!composition_.empty()) dispCaretPos += composition_.size();
        const i32 dispCaret = static_cast<i32>(dispCaretPos);

        scrollY_ = std::clamp(scrollY_, 0.0f, maxScroll);
        if (scrollToCaret_ && lay) {   // 只有光标动过才强制可见（滚轮浏览不被拉回）
            const auto cp = lay->PosOfIndex(dispCaret);
            const f32 lh = cp.height > 0.0f ? cp.height : fontSize * 1.45f;
            if (cp.y < scrollY_) scrollY_ = cp.y;
            else if (cp.y + lh > scrollY_ + cr.h) scrollY_ = cp.y + lh - cr.h;
            scrollY_ = std::clamp(scrollY_, 0.0f, maxScroll);
            scrollToCaret_ = false;
        }

        p.PushClip(cr);

        if (showPlaceholder) {
            auto ph = ui::MakeText(placeholder, fontSize, false, cr.w);
            if (ph) {
                p.DrawText(*ph, Rect{ cr.x, cr.y, cr.w, cr.h }, theme::Tok(ThemeToken::TextMuted), HAlign::Left,
                           VAlign::Top);
            }
        } else if (lay) {
            // 选区底色（按行切矩形）
            if (HasSelection()) {
                const i32 selS = static_cast<i32>(TextToDisp(SelStart()));
                const i32 selE = static_cast<i32>(TextToDisp(SelEnd()));
                const i32 n = std::max(1, lay->LineCount());
                for (i32 i = 0; i < n; ++i) {
                    const auto ln = lay->LineAt(i);
                    const i32 a = std::max(ln.start, selS);
                    const i32 b = std::min(ln.end, selE);
                    if (b <= a) continue;
                    const f32 x1 = lay->PosOfIndex(a).x;
                    f32 x2 = (selE >= ln.end) ? lay->GetSize().w : lay->PosOfIndex(b).x;
                    if (x2 < x1) x2 = x1;
                    const f32 yTop = cr.y + ln.top - scrollY_;
                    if (yTop + ln.height < cr.y || yTop > cr.Bottom()) continue;
                    p.FillRect(Rect{ cr.x + x1, yTop, std::max(1.0f, x2 - x1), ln.height },
                               theme::Tok(ThemeToken::SelectionBg));
                }
            }

            const f32 ty = cr.y - scrollY_;
            if (composition_.empty()) {
                p.DrawText(*lay, Rect{ cr.x, ty, cr.w + 4.0f, totalH + 8.0f }, foreground, HAlign::Left, VAlign::Top);
            } else {
                // IME 组字：把组字串插进显示串另建布局（组字可见、光标跟到组字尾）
                const size_t at = std::min(TextToDisp(caret_), disp.size());
                const std::string tmp = disp.substr(0, at) + composition_ + disp.substr(at);
                auto tl = ui::MakeText(tmp, fontSize, false, cr.w);
                if (tl) p.DrawText(*tl, Rect{ cr.x, ty, cr.w + 4.0f, totalH + 40.0f }, foreground, HAlign::Left,
                                   VAlign::Top);
            }
        }
        // 光标（有选区不画，和 Windows 一致；闪烁走 CaretOn 相位）。
        // ★ 放在 if/else 外面：text 为空显示 placeholder 时也要画光标 —— 原先只在
        //   else-if(lay) 分支里画，空的多行输入框点进去只有占位提示、没有光标（"点空白没光标"）。
        //   组字期间保持常显（光标跟组字串尾，不闪）。
        const bool caretVisible = (!composition_.empty() && IsFocused() && !HasSelection()) || CaretOn();
        if (lay && caretVisible) {
            const auto cp = lay->PosOfIndex(dispCaret);
            const f32 cx = cr.x + cp.x;
            const f32 cy = cr.y + cp.y - scrollY_;
            const f32 ch = std::max(8.0f, cp.height > 0.0f ? cp.height : fontSize * 1.4f);
            p.StrokeLine(Point{ cx, cy }, Point{ cx, cy + ch }, caretColor, 1.6f);
        }
        p.PopClip();

        // 内部滚动条（内容超出可视高度才画）
        if (totalH > cr.h + 0.5f) {
            const f32 thumbH = std::max(20.0f, cr.h * cr.h / totalH);
            const f32 thumbY = cr.y + (cr.h - thumbH) * (maxScroll > 0.0f ? scrollY_ / maxScroll : 0.0f);
            const Rect track{ edit.Right() - kTextPadX * 0.5f - kScrollbarW, cr.y, kScrollbarW, cr.h };
            p.FillRoundRect(track, kScrollbarW * 0.5f, theme::Tok(ThemeToken::Track));
            p.FillRoundRect(Rect{ track.x, thumbY, kScrollbarW, thumbH }, kScrollbarW * 0.5f,
                            theme::Tok(ThemeToken::TextMuted));
        }

        if (!errorText.empty()) {
            if (auto errLayout = ui::MakeText(errorText, fontSize - 1.5f, false, 0.0f)) {
                const f32 ew = errLayout->GetSize().w;
                const f32 ex = edit.x + edit.w - ew - kTextPadX;
                if (ex > edit.x + kTextPadX) {
                    p.DrawText(*errLayout, Rect{ ex, edit.y, ew + 2.0f, 18.0f }, theme::Tok(ThemeToken::Danger),
                               HAlign::Left, VAlign::Middle);
                }
            }
        }
        return;
    }

    // ================= 单行（原逻辑，保持行为不变） =================
    EnsureCaretX();

    // 文本超出可视宽度时，按光标位置左移（简易横向滚动）
    const f32 avail = edit.w - kTextPadX * 2.0f;
    const f32 caretOffset = XAtByte(caret_);
    f32 shift = 0.0f;
    if (caretOffset > avail) shift = avail - caretOffset;

    p.PushClip(Rect{ edit.x + kTextPadX, edit.y, avail, edit.h });

    // 选区底色（画在文字下面）
    if (HasSelection() && !showPlaceholder) {
        const f32 x1 = XAtByte(SelStart()) + shift;
        const f32 x2 = XAtByte(SelEnd()) + shift;
        p.FillRect(Rect{ edit.x + kTextPadX + x1, edit.y + 4.0f, std::max(1.0f, x2 - x1), edit.h - 8.0f },
                   theme::Tok(ThemeToken::SelectionBg));
    }

    const std::string shown = password ? MaskedText() : text;
    auto layout = ui::MakeText(showPlaceholder ? placeholder : shown, fontSize, false, 0.0f);
    p.DrawText(*layout, Rect{ edit.x + kTextPadX + shift, edit.y, 4000.0f, edit.h },
               showPlaceholder ? theme::Tok(ThemeToken::TextMuted) : foreground, HAlign::Left, VAlign::Middle);

    // 组字进行中：文本要分两段画，光标后的内容右移让位给组字串。
    if (IsFocused() && !composition_.empty() && !showPlaceholder) {
        const std::string before = shown.substr(0, std::min(TextToDisp(caret_), shown.size()));
        const std::string after = shown.substr(std::min(TextToDisp(caret_), shown.size()));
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

    // 光标：有选区时不画（和 Windows 一致，避免光标闪在选区里）；闪烁走 CaretOn 相位
    if (CaretOn()) {
        const f32 cx = edit.x + kTextPadX + caretOffset + shift;
        p.StrokeLine(Point{ cx, edit.y + 7.0f }, Point{ cx, edit.y + edit.h - 7.0f }, caretColor, 1.6f);
    }
    p.PopClip();

    // 错误提示：画在输入框右端（框内，右对齐）。不占布局空间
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
bool TextBox::GetImeCaretRect(Rect& out) const {
    if (!IsFocused() || !visible) return false;
    if (readOnly) return false;
    if (multiline) {
        const Rect cr = ContentRect();
        auto lay = MultiLayout(cr.w);
        if (!lay) return false;
        const std::string disp = MaskedText();
        const i32 dispCaret = static_cast<i32>(std::min(TextToDisp(caret_), disp.size()));
        const auto cp = lay->PosOfIndex(dispCaret);
        out = Rect{ cr.x + cp.x, cr.y + cp.y - scrollY_, 1.5f, std::max(8.0f, cp.height) };
        return true;
    }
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
    if (multiline) InvalidateMeasure();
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
    // 多行 / 只读 / 密码（2026-12-19）
    WP_PROP(ti, TextBox, "multiline", multiline, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBox, "readOnly", readOnly, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBox, "password", password, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBox, "maxHeight", maxHeight, wp::Value::From(kUndefined), wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBox, "padding", padding, wp::Value::From(8.0f), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, TextBox, "caretColor", caretColor, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, TextBox, "background", background, ThemeToken::ChipBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, TextBox, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
