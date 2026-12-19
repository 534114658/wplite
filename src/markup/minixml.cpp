#include "markup/minixml.h"

#include <cstdlib>

namespace wp {
namespace {

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
bool IsNameChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
           c == ':' || c == '.';
}

std::string Trim(std::string s) {
    size_t a = 0, b = s.size();
    while (a < b && IsSpace(s[a])) ++a;
    while (b > a && IsSpace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

void AppendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string DecodeEntities(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] != '&') {
            out.push_back(in[i]);
            continue;
        }
        const size_t semi = in.find(';', i);
        if (semi == std::string::npos || semi - i > 12) {
            out.push_back('&');
            continue;
        }
        const std::string ent = in.substr(i + 1, semi - i - 1);
        if (ent == "amp") out.push_back('&');
        else if (ent == "lt") out.push_back('<');
        else if (ent == "gt") out.push_back('>');
        else if (ent == "quot") out.push_back('"');
        else if (ent == "apos") out.push_back('\'');
        else if (!ent.empty() && ent[0] == '#') {
            const bool hex = ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X');
            const long cp = std::strtol(ent.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10);
            if (cp > 0) AppendUtf8(out, static_cast<unsigned>(cp));
        } else {
            out.append(in, i, semi - i + 1);
        }
        i = semi;
    }
    return out;
}

class Parser {
public:
    explicit Parser(const std::string& src) : s_(src) {}

    std::unique_ptr<XmlNode> Parse(std::string& err) {
        // UTF-8 BOM
        if (s_.size() >= 3 && static_cast<unsigned char>(s_[0]) == 0xEF &&
            static_cast<unsigned char>(s_[1]) == 0xBB && static_cast<unsigned char>(s_[2]) == 0xBF) {
            i_ = 3;
        }

        SkipMisc(err);
        if (!err.empty()) return nullptr;

        if (i_ >= s_.size()) {
            err = "文档为空";
            return nullptr;
        }

        std::unique_ptr<XmlNode> root;
        if (!ParseElement(root, err)) return nullptr;

        SkipMisc(err);
        return root;
    }

    int Line() const { return line_; }

private:
    bool StartsWith(const char* t) const {
        const size_t n = std::strlen(t);
        return s_.compare(i_, n, t) == 0;
    }

    void SkipWs() {
        while (i_ < s_.size() && IsSpace(s_[i_])) {
            if (s_[i_] == '\n') ++line_;
            ++i_;
        }
    }

    void SkipUntil(const char* term, std::string& err) {
        const size_t n = std::strlen(term);
        while (i_ < s_.size()) {
            if (s_.compare(i_, n, term) == 0) {
                for (size_t k = 0; k < n; ++k) {
                    if (s_[i_ + k] == '\n') ++line_;
                }
                i_ += n;
                return;
            }
            if (s_[i_] == '\n') ++line_;
            ++i_;
        }
        err = std::string("未找到结束标记 ") + term;
    }

    void SkipMisc(std::string& err) {
        for (;;) {
            SkipWs();
            if (i_ >= s_.size()) return;
            if (StartsWith("<?")) {
                i_ += 2;
                SkipUntil("?>", err);
                if (!err.empty()) return;
            } else if (StartsWith("<!--")) {
                i_ += 4;
                SkipUntil("-->", err);
                if (!err.empty()) return;
            } else if (StartsWith("<!DOCTYPE")) {
                SkipUntil(">", err);
                if (!err.empty()) return;
            } else {
                return;
            }
        }
    }

    std::string ReadName() {
        const size_t start = i_;
        while (i_ < s_.size() && IsNameChar(s_[i_])) ++i_;
        return s_.substr(start, i_ - start);
    }

    bool ParseElement(std::unique_ptr<XmlNode>& out, std::string& err) {
        if (i_ >= s_.size() || s_[i_] != '<') {
            err = "期望 '<'";
            return false;
        }
        ++i_;

        auto node = std::make_unique<XmlNode>();
        node->name = ReadName();
        node->line = line_;
        if (node->name.empty()) {
            err = "标签名为空";
            return false;
        }

        for (;;) {
            SkipWs();
            if (i_ >= s_.size()) {
                err = "标签 <" + node->name + "> 未闭合";
                return false;
            }
            if (StartsWith("/>")) {
                i_ += 2;
                out = std::move(node);
                return true;
            }
            if (s_[i_] == '>') {
                ++i_;
                break;
            }
            const std::string an = ReadName();
            if (an.empty()) {
                err = "标签 <" + node->name + "> 的属性名非法";
                return false;
            }
            SkipWs();
            if (i_ >= s_.size() || s_[i_] != '=') {
                err = "属性 " + an + " 缺少 '='";
                return false;
            }
            ++i_;
            SkipWs();
            if (i_ >= s_.size() || (s_[i_] != '"' && s_[i_] != '\'')) {
                err = "属性 " + an + " 的值需要用引号包裹";
                return false;
            }
            const char quote = s_[i_++];
            const size_t start = i_;
            while (i_ < s_.size() && s_[i_] != quote) {
                if (s_[i_] == '\n') ++line_;
                ++i_;
            }
            if (i_ >= s_.size()) {
                err = "属性 " + an + " 的值未闭合";
                return false;
            }
            node->attrs.emplace_back(an, DecodeEntities(s_.substr(start, i_ - start)));
            ++i_;
        }

        std::string text;
        for (;;) {
            if (i_ >= s_.size()) {
                err = "缺少 </" + node->name + ">";
                return false;
            }
            if (StartsWith("</")) {
                i_ += 2;
                const std::string closing = ReadName();
                SkipWs();
                if (i_ >= s_.size() || s_[i_] != '>') {
                    err = "结束标签 </" + closing + "> 格式错误";
                    return false;
                }
                ++i_;
                if (closing != node->name) {
                    err = "标签不匹配：<" + node->name + "> 配 </" + closing + ">";
                    return false;
                }
                node->text = Trim(DecodeEntities(text));
                out = std::move(node);
                return true;
            }
            if (StartsWith("<!--")) {
                i_ += 4;
                SkipUntil("-->", err);
                if (!err.empty()) return false;
                continue;
            }
            if (s_[i_] == '<') {
                std::unique_ptr<XmlNode> child;
                if (!ParseElement(child, err)) return false;
                node->children.push_back(std::move(child));
                continue;
            }
            const size_t start = i_;
            while (i_ < s_.size() && s_[i_] != '<') {
                if (s_[i_] == '\n') ++line_;
                ++i_;
            }
            text.append(s_, start, i_ - start);
        }
    }

    const std::string& s_;
    size_t i_ = 0;
    int line_ = 1;
};

} // namespace

XmlDocument ParseXml(const std::string& source) {
    XmlDocument doc;
    Parser p(source);
    std::string err;
    doc.root = p.Parse(err);
    if (!err.empty() || !doc.root) {
        doc.error = err.empty() ? "解析失败" : err;
        doc.errorLine = p.Line();
        doc.root.reset();
    }
    return doc;
}

} // namespace wp
