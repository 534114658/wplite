#include "ui/ui_util.h"

namespace wp::ui {

std::shared_ptr<TextLayout> MakeText(const std::string& s, f32 size, bool bold, f32 maxW, bool ellipsis) {
    return TextEngine().CreateLayout(s, size, bold, maxW, ellipsis);
}

HAlign ParseAlign(const std::string& a) {
    if (a == "center") return HAlign::Center;
    if (a == "right") return HAlign::Right;
    return HAlign::Left;
}

VAlign ParseVAlign(const std::string& v) {
    if (v == "center") return VAlign::Middle;
    if (v == "bottom") return VAlign::Bottom;
    return VAlign::Top;
}

std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> SplitList(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char ch : s) {
        if (ch == ',' || ch == '|') {
            out.push_back(Trim(cur));
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty() || !out.empty()) out.push_back(Trim(cur));
    return out;
}

std::string Utf8FromCodepoint(u32 cp) {
    std::string s;
    if (cp < 0x80) {
        s.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return s;
}

} // namespace wp::ui
