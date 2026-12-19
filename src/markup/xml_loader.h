// XML → 元素树：框架的"声明式"入口。
// 标签名直接映射到元对象注册表里的类型名，属性名映射到 PropertyMeta，
// 所以新增一个控件 = 写一个类 + WP_PROP 注册，XML 立刻可用，不需要改解析器。
#pragma once

#include "ui/element.h"
#include "markup/minixml.h"
#include "meta/style.h"

#include <memory>
#include <string>

namespace wp {

class XmlLoader {
public:
    // 失败返回 nullptr，error 里带行号与原因
    static std::unique_ptr<Element> LoadFile(const std::string& path, std::string& error);
    // 名字不叫 LoadString：windows.h 有个 LoadStringW 宏会污染
    static std::unique_ptr<Element> LoadFromSource(const std::string& source, std::string& error);
    // styles 非空时，遇到 <Style> 子节点会收进去而不是当成元素建树。
    // 传 nullptr 时 <Style> 会报"未知元素类型"（和以前行为一致）。
    static std::unique_ptr<Element> Build(const XmlNode& node, std::string& error, StyleSheet* styles = nullptr);
};

} // namespace wp
