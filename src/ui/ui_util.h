// 控件实现共用的零碎工具（不进公开 API，仅 ui 层内部用）
#pragma once

#include "paint/painter.h"

#include <string>
#include <vector>

namespace wp::ui {

// 建文本布局（带上限宽度即自动换行）
std::shared_ptr<TextLayout> MakeText(const std::string& s, f32 size, bool bold, f32 maxW = 0.0f,
                                   bool ellipsis = false);

HAlign ParseAlign(const std::string& a);
VAlign ParseVAlign(const std::string& v);

std::string Trim(const std::string& s);

// 逗号/竖线分隔的列表文本 → 字符串数组（"JPEG,PNG|TIFF" → 3 项）
std::vector<std::string> SplitList(const std::string& s);

// 单个 UTF-32 码点 → UTF-8 字节串（文本框逐字输入用）
std::string Utf8FromCodepoint(u32 cp);

} // namespace wp::ui
