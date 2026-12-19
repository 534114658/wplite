// 外部主题文件：用 XML 定义/覆盖一套配色，不用重编译。
//
// 文件格式（最小但够用）：
//   <Theme name="my-blue" label="我的蓝" dark="false">
//     <Color token="Accent"     value="#4A9EFF"/>
//     <Color token="WindowBg"   value="#FAFAFA"/>
//     <Color token="TextPrimary" value="#202020"/>
//   </Theme>
//
// 设计取舍：
//   - **只支持"覆盖"而不是"全量定义"**。文件里没写的令牌回退到内置的同名主题或默认主题，
//     否则每加一个令牌，所有外部主题文件都得跟着补一条。
//   - **走 minixml**（框架自己的解析器），不引第三方的。它有行号错误定位，
//     改坏了能直接告诉用户"第 7 行：未知令牌名 Xyz"，而不是"解析失败"。
//   - 热重载由宿主轮询 mtime（和 layout.xml 一样的机制），本文件只负责"从文件加载一套 ThemeDef"。
#pragma once

#include "theme/theme.h"

#include <string>

namespace wp {
namespace theme {

// 从文件加载。成功时把结果注册到主题表（同名覆盖），并返回 true。
// error 里带行号与原因。
bool LoadThemeFile(const std::string& path, std::string& error);

// 从字符串加载（测试用 / 内嵌主题用）。name 从 XML 的 name 属性取。
bool LoadThemeText(const std::string& text, std::string& error);

// 内置主题 + 已加载的外部主题里是否已有这个名字
bool Exists(std::string_view name);

}  // namespace theme
}  // namespace wp
