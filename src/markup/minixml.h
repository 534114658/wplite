// 自研极简 XML 解析器（只为 UI 标记语言服务）。
// 不引 pugixml/tinyxml 的理由：依赖面归零，错误定位可控，实现量 ~300 行。
// 支持：声明/注释/元素/属性(单双引号)/文本/自闭合/实体与数字引用。
// 不支持（本项目用不到）：DTD、命名空间语义、CDATA、处理指令语义。
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace wp {

struct XmlNode {
    std::string name;
    std::string text; // 直接子文本，首尾已裁剪
    std::vector<std::pair<std::string, std::string>> attrs;
    std::vector<std::unique_ptr<XmlNode>> children;
    int line = 1;

    const std::string* Attr(const std::string& key) const {
        for (const auto& kv : attrs) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

struct XmlDocument {
    std::unique_ptr<XmlNode> root;
    std::string error;
    int errorLine = 0;

    bool ok() const { return root != nullptr && error.empty(); }
};

XmlDocument ParseXml(const std::string& source);

} // namespace wp
