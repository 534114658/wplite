#include "theme/theme_file.h"

#include "core/base.h"
#include "markup/minixml.h"

#include <fstream>
#include <iterator>
#include <string>

namespace wp {
namespace theme {

namespace {
// 颜色解析直接复用 Color::Hex（画家层已经在用，语义一致）。
// 只做一层"格式对不对"的校验，好在错误里带行号告诉用户写错了什么。
bool ParseHex(const std::string& s, Color& out) {
    if (s.size() != 7 && s.size() != 9) return false;
    if (s.front() != '#') return false;
    for (size_t i = 1; i < s.size(); ++i) {
        const char c = s[i];
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    out = Color::Hex(s);
    return true;
}

}  // namespace

bool Exists(std::string_view name) {
    for (const auto& t : All()) {
        if (t.name == name) return true;
    }
    return false;
}

bool LoadThemeText(const std::string& text, std::string& error) {
    XmlDocument doc = ParseXml(text);
    if (!doc.ok()) {
        error = "第 " + std::to_string(doc.errorLine) + " 行：" + doc.error;
        return false;
    }
    if (doc.root->name != "Theme") {
        error = "第 " + std::to_string(doc.root->line) + " 行：根节点必须是 <Theme>，实际是 <" +
                doc.root->name + ">";
        return false;
    }

    ThemeDef def;
    if (const auto* n = doc.root->Attr("name")) def.name = *n;
    if (def.name.empty()) {
        error = "第 " + std::to_string(doc.root->line) + " 行：<Theme> 必须写 name 属性";
        return false;
    }
    if (const auto* l = doc.root->Attr("label")) def.label = *l;
    if (def.label.empty()) def.label = def.name;
    if (const auto* d = doc.root->Attr("dark")) def.dark = (*d == "true" || *d == "1");

    // 基底：同名主题已存在就基于它覆盖（热重载时这是必须的 —— 否则改一个颜色
    // 会把其他令牌重置成默认主题的值，用户会看到"只改了一个颜色，别的全变了"）。
    // 不存在就以默认主题为基底。
    const ThemeDef* base = nullptr;
    for (const auto& t : All()) {
        if (t.name == def.name) {
            base = &t;
            break;
        }
    }
    if (!base) {
        for (const auto& t : All()) {
            if (t.name == DefaultName()) {
                base = &t;
                break;
            }
        }
    }
    if (base) {
        for (size_t i = 0; i < static_cast<size_t>(ThemeToken::Count); ++i) def.color[i] = base->color[i];
    }

    int applied = 0;
    for (const auto& child : doc.root->children) {
        if (child->name != "Color") {
            error = "第 " + std::to_string(child->line) + " 行：<Theme> 下只允许 <Color>";
            return false;
        }
        const auto* tok = child->Attr("token");
        const auto* val = child->Attr("value");
        if (!tok || !val) {
            error = "第 " + std::to_string(child->line) + " 行：<Color> 需要 token 和 value";
            return false;
        }
        ThemeToken t;
        if (!TryTokenByName(*tok, t)) {
            error = "第 " + std::to_string(child->line) + " 行：未知令牌名 \"" + *tok + "\"";
            return false;
        }
        Color c;
        if (!ParseHex(*val, c)) {
            error = "第 " + std::to_string(child->line) + " 行：颜色值必须是 #RRGGBB 或 #AARRGGBB，实际是 \"" +
                    *val + "\"";
            return false;
        }
        def.color[static_cast<size_t>(t)] = c;
        ++applied;
    }

    RegisterTheme(def);
    LogInfo("[theme] 已加载主题 \"%s\"（%d 个令牌覆盖，dark=%d）", def.name.c_str(), applied, def.dark ? 1 : 0);
    return true;
}

bool LoadThemeFile(const std::string& path, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "无法打开主题文件：" + path;
        return false;
    }
    const std::string text{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
    return LoadThemeText(text, error);
}

}  // namespace theme
}  // namespace wp