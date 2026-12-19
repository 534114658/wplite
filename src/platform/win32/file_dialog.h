// 系统文件对话框：选文件 / 选文件夹 / 选保存路径。
//
// 返回 UTF-8 路径字符串，**空串 = 用户取消**（不是错误，调用方不必区分）。
// 全部走 IFileDialog：选文件夹用 FOS_PICKFOLDERS——这是唯一正规的"选目录"方式。
// （C# 里因为没有对应的托管 API，常见做法是 OpenFileDialog + 在文件名框预填占位名
//  再取父目录，体验很差。这里不采用。）
#pragma once

#include <string>

namespace wp {

class Window;

class FileDialog {
public:
    // filter 语法与 Win32 OPENFILENAME 同风格，用 '|' 分隔"名称"与"通配符"，成对出现：
    //   "图片文件|*.jpg;*.png;*.bmp|所有文件|*.*"
    // 传空串 = 不限制。多个通配符用 ';' 分隔（IFileDialog 会自动拆）。
    static std::string OpenFile(Window* owner, const std::string& title, const std::string& filter);

    // 选文件夹。initialDir 为空则用系统默认（上次位置 / 文档目录）。
    static std::string PickFolder(Window* owner, const std::string& title, const std::string& initialDir = "");

    // 选保存路径。defaultName 会预填到文件名框。
    static std::string SaveFile(Window* owner, const std::string& title, const std::string& filter,
                                const std::string& defaultName = "");
};

} // namespace wp
