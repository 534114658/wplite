// 库对外部系统库的自动链接声明（MSVC 专用，#pragma comment 在其他编译器上被忽略）。
//
// 为什么必须有这个文件：CMake 里 `target_link_libraries(wplite PUBLIC d2d1 dwrite ...)`
// 只对"用 CMake target_link_libraries 引用 wplite 的项目"生效 —— PUBLIC 依赖会传播到
// 那些 target 上。但**直接链接 wplite.lib 的项目（VS 工程手写 AdditionalDependencies）
// 拿不到任何传播**，必须在自己的工程里手抄一遍库清单。
//
// 后果是：库内部换一个 Win32 API（比如加 IME 用 imm32、加暗色标题栏用 dwmapi），
// 所有"直接链 .lib"的使用方立刻 LNK2001。而**报错位置在使用方、责任在库** ——
// 使用方看到 LNK2001 第一反应是查自己的 vcxproj，很难想到是库没声明。
//
// 实际项目里踩到过：库加了 IME 后使用方报
// `LNK2001: 无法解析的外部符号 ImmGetContext`，手加 imm32.lib/dwmapi.lib 才好。
//
// 用 `#pragma comment(lib, ...)` 而不是要求使用方改工程：
// 1. 这些是**实现细节**，使用方不该知道库内部用了 IME 还是 DWM —— 这正是"库"要封装的东西
// 2. `#pragma comment(lib)` 是**幂等**的：使用方手写了也不会重复链接，双向兼容
// 3. 以后再加系统库时只改这一处，所有使用方自动跟上
//
// 判据（已进 readme00 踩坑表）：
// **库新增系统 API 依赖时，链接器报错的位置在"使用方"，但责任在"库"。**
#pragma once

#if defined(_MSC_VER)

// 渲染
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

// 基础 Win32
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comctl32.lib")

// IME 组字（ImmGetContext / ImmAssociateContextEx / ImmSetCompositionWindow ...）
#pragma comment(lib, "imm32.lib")

// 标题栏跟随主题（DwmSetWindowAttribute）
#pragma comment(lib, "dwmapi.lib")

#endif  // _MSC_VER
