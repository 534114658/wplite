#include "ui/controls/button.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>

namespace wp {

Size Button::MeasureOverride(Size available) {
    if (!icon.empty()) {
        // 图标按钮：正方形小块（工具栏用），尺寸由 XML 的 width/height 决定
        const f32 w = width > 0.0f ? width : 30.0f;
        return Size{ w, height > 0.0f ? height : 30.0f };
    }
    auto l = ui::MakeText(text, 14.0f, true, 0.0f);
    const f32 w = (l ? l->GetSize().w : 40.0f) + 36.0f;
    return Size{ width > 0.0f ? width : (available.w > 0.0f ? std::min(available.w, w) : w), 36.0f };
}

void Button::Render(Painter& p) {
    if (!icon.empty()) {
        // ---- 图标按钮（工具栏）：ghost 无底色，选中/悬停才铺一层 ----
        if (selected) {
            // 选中底用 SelectedBg 而不是 background：background(#E1E1E1) 在窗口背景上只差 15/255，看不出来
            p.FillRoundRect(absBounds, 6.0f, theme::Tok(ThemeToken::SelectedBg));
        } else if (hovered_) {
            Color hover = theme::Tok(ThemeToken::ChipBg);
            hover.a = 0.9f;
            p.FillRoundRect(absBounds, 6.0f, hover);
        }
        if (pressed_ && !selected) {
            Color press = theme::Tok(ThemeToken::ChipBg);
            press.a = 0.55f;
            p.FillRoundRect(absBounds, 6.0f, press);
        }

        // 图标按 24 网格 1:1 渲染（见 StrokeSvgPath 的 gridSize 说明），
        // 所以框要尽量接近 24：30px 按钮给 24px 图标，pad 取 3。
        const f32 pad = std::max(3.0f, std::min(absBounds.w, absBounds.h) * 0.10f);
        const Rect box{ absBounds.x + pad, absBounds.y + pad, absBounds.w - pad * 2.0f, absBounds.h - pad * 2.0f };
        Color col = selected ? theme::Tok(ThemeToken::AccentText) : iconColor;
        if (!enabled) col = col.WithAlpha(0.35f);
        p.StrokeSvgPath(icon, box, col, 1.6f, 24.0f);   // 24 = 图标设计网格
        return;
    }

    // ---- 文字按钮 ----
    // ghost 语义（三种组合）：
    //   ghost=false, selected=false → 实心主按钮（background 底 + 白字），默认
    //   ghost=true,  selected=false → 透明按钮（无底，悬停浅底 + 深色字），做工具栏/tab 未选中
    //   selected=true（不论 ghost）→ background 底 + 白字，做 tab 选中态
    Color bg = background;
    Color fg = foreground;

    if (ghost && !selected) {
        fg = iconColor; // 默认 TextPrimary，透明按钮用深色字
        // ghost 按钮本身没有底色，悬停底只能取"最接近的中性色"——这里用 ChipBg 派生。
        // 但方向要跟 background 语义一致：亮主题压暗、暗主题提亮（StateTint 内部判断）。
        if (pressed_) {
            Color press = StateTint(theme::Tok(ThemeToken::ChipBg), 0.26f, 0.16f);
            press.a = 0.75f;
            p.FillRoundRect(absBounds, 8.0f, press);
        } else if (hovered_) {
            Color hover = StateTint(theme::Tok(ThemeToken::ChipBg), 0.14f, 0.08f);
            hover.a = 0.9f;
            p.FillRoundRect(absBounds, 8.0f, hover);
        }
        // 不填充 = 完全透明
    } else {
        // 悬停/按下从 background 派生，而不是硬切一个无关令牌。
        //
        // 原来是 `bg = Tok(ChipHover)` —— 那意味着 background 属性在 hover 态被完全忽略，
        // 于是「样式改 background」「Transition 插值 background」全部无效（实测：动画 from/to
        // 都对，画面却是 ChipHover 的浅蓝）。属性系统管不到的地方，一切绑定和动画都是假的。
        //
        // 派生用 StateTint（亮底压暗 / 暗底提亮），不能一律混白：
        // `Mix(bg, white, 0.14)` 的差值上限是 35.7/255，而浅色底（本框架的主力主题）
        // 只有 4/255 —— 肉眼完全看不出。详见 core/base.h 里 StateTint 的注释。
        if (pressed_) {
            bg = StateTint(background, 0.26f, 0.16f);
        } else if (hovered_) {
            bg = StateTint(background, 0.14f, 0.08f);
        }
        p.FillRoundRect(absBounds, 8.0f, bg);
    }

    if (!enabled) {
        // 禁用态：底和字都淡化，让用户一眼看出"现在不能点"
        bg = bg.WithAlpha(0.40f);
        fg = fg.WithAlpha(0.40f);
    }

    // 实心按钮描 1px 边框，颜色与底色反相（深底白框 / 浅底黑框）。
    // 用 fg（= AccentText）正好就是"和底色反相的那个"：
    //   csharp-default: background #E1E1E1 浅灰底 → AccentText #000000 黑框
    //   vscode-dark:    background #3A3A3A 深灰底 → AccentText #FFFFFF 白框
    // ghost 按钮不加（透明按钮加框就不 ghost 了）；图标按钮走上面的分支，也不受影响。
    p.StrokeRoundRect(absBounds, 8.0f, fg, 1.0f);

    auto l = ui::MakeText(text, 14.0f, true, 0.0f);
    p.DrawText(*l, absBounds, fg, HAlign::Center, VAlign::Middle);
}

bool Button::OnMouseDown(Point) {
    if (!enabled) return false; // 禁用：不响应，也不拿捕获
    pressed_ = true;
    SetVisualState("pressed");
    InvalidateVisual();
    return true; // 拿捕获，等抬起时再触发回调
}

void Button::OnMouseMove(Point p, bool dragging) {
    if (!enabled) {
        if (hovered_) { hovered_ = false; SetVisualState(""); InvalidateVisual(); }
        return;
    }
        if (dragging) return;
        const bool hovered = absBounds.Contains(p);
        if (hovered != hovered_) {
        hovered_ = hovered;
        SetVisualState(hovered ? "hover" : (pressed_ ? "pressed" : ""));
        InvalidateVisual();
    }
}

void Button::OnMouseLeave() {
    if (hovered_) {
        hovered_ = false;
        InvalidateVisual();
    }
}

void Button::OnMouseUp(Point p) {
    if (!pressed_) return;
    pressed_ = false;
    SetVisualState(hovered_ ? "hover" : "");
    InvalidateVisual();
    // 只有"按下和抬起都在按钮内"才算点击（和 Win32 按钮语义一致）。
    // 拷贝一份再调：回调里可能调 Window::Close()，那会销毁整个元素树，
    // 包括正在执行的这个 std::function —— 直接调就是 use-after-free。
    if (absBounds.Contains(p)) {
        if (clickHandler) {
            auto handler = clickHandler;
            handler();
        } else {
            InvokeCommand();
        }
    }
}

void Button::InvokeCommand() {
    if (command.empty()) return;
    Object* dc = FindDataContext();
    if (!dc) {
        LogInfo("[command] Button 触发了命令 \"%s\"，但当前没有 DataContext", command.c_str());
        return;
    }
    dc->InvokeCommand(command);
}

bool Button::WantsHandCursor(Point) const { return enabled; }

WP_TYPE_BEGIN(Button, "Button", Element)
    WP_PROP(ti, Button, "text", text, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Button, "command", command, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, Button, "icon", icon, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, Button, "selected", selected, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP(ti, Button, "ghost", ghost, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP(ti, Button, "enabled", enabled, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Button, "background", background, ThemeToken::Accent, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Button, "foreground", foreground, ThemeToken::AccentText, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Button, "iconColor", iconColor, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
