// 主题注册表：一套令牌取值 = 一个主题。
//
// 运行时切换：theme::Apply("vscode-dark") → 宿主对整棵树 RefreshTheme()
// → 未被 XML 显式赋值的颜色属性重新按令牌解析 → 重绘。
#pragma once

#include "core/base.h"
#include "theme/tokens.h"

#include <string>
#include <string_view>
#include <vector>

namespace wp {

struct ThemeDef {
    std::string name;  // 唯一标识，XML 里写这个
    std::string label; // 展示名
    bool dark = true;
    Color color[static_cast<size_t>(ThemeToken::Count)]{};

    Color Get(ThemeToken t) const {
        const auto i = static_cast<size_t>(t);
        if (i >= static_cast<size_t>(ThemeToken::Count)) return Color{};
        // SliderFill 未显式指定（alpha == 0 表示"继承"）时跟着 Accent 走。
        //
        // 为什么要这条默认：改 Accent 是为了"整体换主色调"，用户预期是滑块也跟着变。
        // 之前 SliderFill 是独立硬编码值，表现成"改了 Accent，按钮变了、滑块没变" ——
        // 这不是"允许独立配色"的优点，而是"忘记同步"的 bug 观感。
        // 需要独立配色时，照样能在 theme.xml 里显式写 SliderFill。
        if (t == ThemeToken::SliderFill) {
            const Color own = color[i];
            if (own.a > 0.001f) return own;
            return color[static_cast<size_t>(ThemeToken::Accent)];
        }
        return color[i];
    }
};

namespace theme {

const std::vector<ThemeDef>& All();
const ThemeDef& Current();

// 按名切换；名字不存在返回 false 且不改动当前主题
bool Apply(std::string_view name);

// 取当前主题下某令牌的颜色（未知令牌返回透明黑）
Color Tok(ThemeToken t);

// 按名字找令牌（大小写不敏感）。XML 里可以让颜色属性直接写令牌名：
//   <VStack background="CardBg"/>   ← 跟着主题变
//   <VStack background="#FFFFFF"/>  ← 写死，不跟主题
bool TryTokenByName(std::string_view name, ThemeToken& out);

// 字符串 → 颜色：先按令牌名查，再按 #RRGGBB / #AARRGGBB 解析
bool TryParseColor(std::string_view text, Color& out);

// 注册一套主题（同名覆盖）。外部 theme.xml 加载后调用。
void RegisterTheme(const ThemeDef& def);
// 默认主题名（首次启动 / 主题名写错时回退）
const char* DefaultName();

} // namespace theme
} // namespace wp
