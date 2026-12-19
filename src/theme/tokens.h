// 主题令牌：颜色的"语义名"。
//
// 控件属性不绑死具体色值，而是绑令牌名；主题切换时未被子元素显式覆盖的属性
// 会自动跟着令牌走（这是依赖属性优先级链里 Default 级的表现）。
#pragma once

#include "core/base.h"

#include <string_view>

namespace wp {

enum class ThemeToken : u8 {
    None = 0,

    // 表面
    WindowBg,
    CardBg,
    CardBorder,
    Divider,
    PopoverBg,
    ChipBg,
    ChipHover,
    HoverBg,
    Track,
    ImageBg,

    // 文字
    TextPrimary,
    TextSecondary,
    TextMuted,
    AccentText,

    // 语义
    Accent,
    Success,
    Warning,
    Danger,

    // 控件专用（唯一被允许用彩色的一组，其余保持灰阶）
    // SliderFill：滑块的"已选轨道"和把手外圈。
    // 不直接复用 Accent —— 按钮的 Accent 在灰阶主题里是浅灰（WinForms 观感），
    // 滑块却需要一个能在灰轨道上跳出来的颜色，两者语义不同。
    SliderFill,
    // SelectionBg：文本选中底色（TextBox / LogView）。
    // 同理不能复用 Accent：Accent 是浅灰，再乘半透明几乎和背景一个色（实测差 8/255），
    // 拖选时"看起来没反应"。文本选中在 Windows/WPF/VS Code 里都是蓝底，属于通用语义。
    SelectionBg,
    // SelectedBg：工具栏/列表的"选中项"底色。
    // 不能复用 Accent：Accent(#E1E1E1) 在窗口背景(#F0F0F0)上只差 15/255，
    // 选中项几乎看不出被选中。选中反馈必须醒目。
    SelectedBg,

    Count
};

const char* TokenName(ThemeToken t);
bool ParseToken(std::string_view name, ThemeToken& out);

} // namespace wp
