// 便捷模态提示框：一行调用，按文本自动定宽高。
//
// 为什么类名是 MsgBox 而不是 MessageBox：
//   windows.h 把 MessageBox 宏定义成 MessageBoxA/W，`wp::MessageBox` 在预处理阶段
//   就会被替换成 `wp::MessageBoxW`，编译不过。同理不能用 #undef 绕（那会破坏
//   调用方后续用 Win32 MessageBox 的能力）。MsgBox 是唯一不冲突且一眼能懂的写法。
//
// 为什么值得做成控件（而不是让调用方自己拼 ShowDialog）：
//   "按文本长度自动算窗口尺寸"需要测量文本 + 处理换行 + 留白，手写每次都要
//   试数字；封装一次，调用方永远只写一行。锁频这类"成功/失败必须让用户看到"
//   的流程里，日志区提示容易被漏看。
#pragma once

#include <string>

namespace wp {

class Window;

enum class MsgBoxButtons {
    OK,       // 只有"确定"
    OKCancel, // "确定" / "取消"
    YesNo,    // "是" / "否"
};

enum class MsgBoxResult {
    None,   // 窗口被直接关掉（点 X / Esc），没有明确选择
    OK,
    Cancel,
    Yes,
    No,
};

class MsgBox {
public:
    // 模态弹窗。owner 为空则无所有者（独立窗口）。
    // 返回用户的选择；点标题栏 X 关闭时返回 None。
    static MsgBoxResult Show(Window* owner, const std::string& title, const std::string& text,
                             MsgBoxButtons buttons = MsgBoxButtons::OK);

    // 便捷：只有一个"确定"按钮，返回值忽略
    static void Info(Window* owner, const std::string& title, const std::string& text);

    // 便捷：是/否，true = 是
    static bool Confirm(Window* owner, const std::string& title, const std::string& text);
};

} // namespace wp
