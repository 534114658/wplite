#include "platform/win32/message_box.h"

#include "paint/painter.h"
#include "platform/win32/window.h"
#include "ui/containers/hstack.h"
#include "ui/containers/vstack.h"
#include "ui/controls/button.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"
#include "ui/root_view.h"

#include <algorithm>
#include <memory>

namespace wp {

namespace {

constexpr f32 kPad = 24.0f;        // 内容四周留白
constexpr f32 kSpacing = 20.0f;    // 文本与按钮行之间
constexpr f32 kBtnHeight = 36.0f;  // 与 Button 默认高一致
constexpr f32 kBtnMinWidth = 88.0f;
constexpr f32 kMaxTextWidth = 380.0f; // 超过就换行
constexpr f32 kMinTextWidth = 120.0f;
constexpr f32 kFontSize = 14.0f;

// 一个按钮：文本 + 点击后设返回值并关窗
Button* MakeButton(const char* text, bool primary, MsgBoxResult result, Window* dlg,
                   MsgBoxResult* out) {
    auto* b = new Button();
    b->text = text;
    b->height = kBtnHeight;
    b->width = kBtnMinWidth;
    if (!primary) b->ghost = true; // 次要按钮用 ghost（透明底）
    b->clickHandler = [dlg, out, result]() {
        *out = result;
        dlg->DialogResult = (result == MsgBoxResult::OK || result == MsgBoxResult::Yes);
        dlg->Close();
    };
    return b;
}

} // namespace

MsgBoxResult MsgBox::Show(Window* owner, const std::string& title, const std::string& text,
                                  MsgBoxButtons buttons) {
    // ---- 1. 测量文本，算出窗口尺寸 ----
    auto layout = TextEngine().CreateLayout(text, kFontSize, false, kMaxTextWidth);
    Size textSize = layout ? layout->GetSize() : Size{ kMinTextWidth, kFontSize * 1.4f };
    textSize.w = std::clamp(textSize.w, kMinTextWidth, kMaxTextWidth);
    if (textSize.h <= 0.0f) textSize.h = kFontSize * 1.4f;

    // 按钮行宽度按按钮数量估（每个至少 kBtnMinWidth + spacing）
    const int btnCount = (buttons == MsgBoxButtons::OK) ? 1 : 2;
    const f32 btnRowW = static_cast<f32>(btnCount) * kBtnMinWidth + static_cast<f32>(btnCount - 1) * 8.0f;

    const f32 contentW = std::max(textSize.w, btnRowW);
    const f32 winW = contentW + kPad * 2.0f;
    const f32 winH = textSize.h + kSpacing + kBtnHeight + kPad * 2.0f;

    LogInfo("[msgbox] textLayout=%.1fx%.1f  contentW=%.1f  win=%.1fx%.1f", textSize.w, textSize.h, contentW, winW,
            winH);

    // ---- 2. 构建元素树（不用 XML，免去转义） ----
    Window dlg;
    dlg.Title = title;
    dlg.Width = winW;
    dlg.Height = winH;
    // 提示框比主窗口默认下限（460×420）小，必须放开，否则会被 WM_GETMINMAXINFO 撑大
    dlg.MinWidth = winW;
    dlg.MinHeight = winH;
    dlg.Owner = owner;

    MsgBoxResult result = MsgBoxResult::None;

    auto root = std::make_unique<RootView>();
    auto* v = new VStack();
    v->padding = kPad;
    v->spacing = kSpacing;
    root->Add(v);

    auto* tb = new TextBlock();
    tb->text = text;
    tb->fontSize = kFontSize;
    v->Add(tb);

    auto* row = new HStack();
    row->spacing = 8.0f;
    row->stretchHeight = false;
    v->Add(row);

    // 弹性占位：HStack 会把剩余宽度平分给不定宽的子元素，
    // 所以放一个空 TextBlock 吃掉左侧空白，按钮自然被推到右边。
    auto* spacer = new TextBlock();
    spacer->text = "";
    row->Add(spacer);

    // 次要按钮靠左，主按钮靠右（按钮 width 固定，HStack 会把剩余空间平分给不设宽的子元素；
    // 这里用两个各占一半的 VStack 占位太绕，直接按顺序加，靠右对齐交给主按钮排最后）
    switch (buttons) {
    case MsgBoxButtons::OK:
        row->Add(MakeButton("确定", true, MsgBoxResult::OK, &dlg, &result));
        break;
    case MsgBoxButtons::OKCancel:
        row->Add(MakeButton("取消", false, MsgBoxResult::Cancel, &dlg, &result));
        row->Add(MakeButton("确定", true, MsgBoxResult::OK, &dlg, &result));
        break;
    case MsgBoxButtons::YesNo:
        row->Add(MakeButton("否", false, MsgBoxResult::No, &dlg, &result));
        row->Add(MakeButton("是", true, MsgBoxResult::Yes, &dlg, &result));
        break;
    }

    dlg.SetContent(std::move(root));
    dlg.ShowDialog(owner);
    return result;
}

void MsgBox::Info(Window* owner, const std::string& title, const std::string& text) {
    Show(owner, title, text, MsgBoxButtons::OK);
}

bool MsgBox::Confirm(Window* owner, const std::string& title, const std::string& text) {
    return Show(owner, title, text, MsgBoxButtons::YesNo) == MsgBoxResult::Yes;
}

} // namespace wp
