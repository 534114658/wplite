#include "core/base.h"

#include <cctype>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace wp {
namespace {

struct NamedColor {
    const char* name;
    u32 rgb;
};

constexpr NamedColor kNamed[] = {
    { "black", 0x000000 }, { "white", 0xffffff }, { "red", 0xff0000 },
    { "green", 0x008000 }, { "blue", 0x0000ff }, { "gray", 0x808080 },
    { "transparent", 0x000000 },
};

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

Color Color::Hex(std::string_view s) {
    // 去空白
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);

    if (!s.empty() && s.front() == '#') {
        s.remove_prefix(1);
        auto nib = [&](int i) { return static_cast<u32>(HexDigit(s[static_cast<size_t>(i)])); };
        if (s.size() == 6) {
            u32 v = (nib(0) << 20) | (nib(1) << 16) | (nib(2) << 12) | (nib(3) << 8) | (nib(4) << 4) | nib(5);
            return Color{ ((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, (v & 0xff) / 255.0f, 1.0f };
        }
        if (s.size() == 8) {
            u32 v = 0;
            for (int i = 0; i < 8; ++i) {
                int d = HexDigit(s[static_cast<size_t>(i)]);
                if (d < 0) break;
                v = (v << 4) | static_cast<u32>(d);
            }
            return Color{ ((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, (v & 0xff) / 255.0f, ((v >> 24) & 0xff) / 255.0f };
        }
        if (s.size() == 3) {
            u32 v = (nib(0) * 17 << 16) | (nib(1) * 17 << 8) | (nib(2) * 17);
            return Color{ ((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, (v & 0xff) / 255.0f, 1.0f };
        }
        return Color{ 1.0f, 0.0f, 1.0f, 1.0f }; // 解析失败：洋红，肉眼可辨
    }

    std::string lower(s);
    for (auto& c : lower) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
    for (const auto& nc : kNamed) {
        if (lower == nc.name) {
            return Color{ ((nc.rgb >> 16) & 0xff) / 255.0f, ((nc.rgb >> 8) & 0xff) / 255.0f, (nc.rgb & 0xff) / 255.0f,
                          lower == "transparent" ? 0.0f : 1.0f };
        }
    }
    return Color{ 1.0f, 0.0f, 1.0f, 1.0f };
}

u32 Color::ToArgb() const {
    auto q = [](f32 v) { return static_cast<u32>(Clamp01(v) * 255.0f + 0.5f); };
    return (q(a) << 24) | (q(r) << 16) | (q(g) << 8) | q(b);
}

void LogInfo(const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return;
#ifdef _WIN32
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");

    // 同时落到 %TEMP%\wpflite.log，方便无控制台的 GUI 程序排查
    static FILE* fp = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        char path[MAX_PATH]{};
        const DWORD len = GetTempPathA(MAX_PATH, path);
        if (len > 0 && len < MAX_PATH - 32) {
            strcat_s(path, sizeof(path) - len, "wpflite.log");
            fp = std::fopen(path, "a");
        }
    }
    if (fp) {
        std::fputs(buf, fp);
        std::fputc('\n', fp);
        std::fflush(fp);
    }
#endif
    std::fputs(buf, stderr);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

bool LogEnabled(const char* category) {
    // 环境变量只读一次（进程内不变）
    static const std::string spec = []() {
#ifdef _WIN32
        char buf[256]{};
        const DWORD n = ::GetEnvironmentVariableA("WP_LOG", buf, sizeof(buf));
        return (n > 0 && n < sizeof(buf)) ? std::string(buf) : std::string();
#else
        const char* v = std::getenv("WP_LOG");
        return v ? std::string(v) : std::string();
#endif
    }();

    if (spec.empty()) return false;
    if (spec == "1" || spec == "all" || spec == "*") return true;
    if (!category || !*category) return false;

    // 逗号分隔的类别列表，允许空格
    size_t pos = 0;
    while (pos <= spec.size()) {
        const size_t comma = spec.find(',', pos);
        const size_t end = (comma == std::string::npos) ? spec.size() : comma;
        size_t b = pos, e = end;
        while (b < e && (spec[b] == ' ' || spec[b] == '\t')) ++b;
        while (e > b && (spec[e - 1] == ' ' || spec[e - 1] == '\t')) --e;
        if (spec.compare(b, e - b, category) == 0) return true;
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    return false;
}

// 版本号来自 CMake（WP_VERSION_STR）与编译期时间戳。// 加时间戳是为了分辨"同一版本号、不同批次的库"——调用方拿旧 lib 时报的
// 问题往往看起来像源码 bug，有构建时间才能一眼排除。
const char* VersionString() {
#ifdef WP_VERSION_STR
    static const std::string kVer = std::string("WpfLite ") + WP_VERSION_STR + " (" __DATE__ " " __TIME__ ")";
#else
    static const std::string kVer = std::string("WpfLite (dev) (" __DATE__ " " __TIME__ ")");
#endif
    return kVer.c_str();
}

std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

size_t PrevCodepoint(const std::string& s, size_t pos) {
    if (pos == 0 || pos > s.size()) return 0;
    size_t i = pos - 1;
    // 回退到上一个 UTF-8 首字节（0b10xxxxxx 是续字节）
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    return i;
}

size_t NextCodepoint(const std::string& s, size_t pos) {
    if (pos >= s.size()) return s.size();
    size_t i = pos + 1;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    return i;
}
// UTF-8 字节偏移处的码点值（越界返回 0）。与 NextCodepoint 配套做码点遍历。
// 注意首字节必须剥掉前导位（0xE0 段剥 4 位、0xF0 段剥 3 位），否则解码值虚大、
// "cp > 0xFFFF 判代理对"恒真，UTF-16 单元计数会翻倍（曾导致拖选换算错一个字）。
u32 DecodeAt(const std::string& s, size_t pos) {
    if (pos >= s.size()) return 0;
    const unsigned char c = static_cast<unsigned char>(s[pos]);
    if (c < 0x80) return c;
    u32 cp;
    size_t extra;
    if (c >= 0xF0)      { cp = c & 0x07u; extra = 3; }
    else if (c >= 0xE0) { cp = c & 0x0Fu; extra = 2; }
    else if (c >= 0xC0) { cp = c & 0x1Fu; extra = 1; }
    else return 0;  // 连续字节（非法起始位置）
    for (size_t k = 1; k <= extra && pos + k < s.size(); ++k) {
        cp = (cp << 6) | (static_cast<unsigned char>(s[pos + k]) & 0x3Fu);
    }
    return cp;
}
} // namespace wp
