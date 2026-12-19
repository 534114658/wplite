#include "theme/theme.h"

#include <array>

namespace wp {

namespace {

struct TokenNameEntry {
    ThemeToken token;
    const char* name;
};

// 顺序必须与 ThemeToken 一致（表驱动，避免手写 switch）
constexpr std::array<TokenNameEntry, static_cast<size_t>(ThemeToken::Count)> kTokenNames{ {
    { ThemeToken::None, "None" },
    { ThemeToken::WindowBg, "WindowBg" },
    { ThemeToken::CardBg, "CardBg" },
    { ThemeToken::CardBorder, "CardBorder" },
    { ThemeToken::Divider, "Divider" },
    { ThemeToken::PopoverBg, "PopoverBg" },
    { ThemeToken::ChipBg, "ChipBg" },
    { ThemeToken::ChipHover, "ChipHover" },
    { ThemeToken::HoverBg, "HoverBg" },
    { ThemeToken::Track, "Track" },
    { ThemeToken::ImageBg, "ImageBg" },
    { ThemeToken::TextPrimary, "TextPrimary" },
    { ThemeToken::TextSecondary, "TextSecondary" },
    { ThemeToken::TextMuted, "TextMuted" },
    { ThemeToken::AccentText, "AccentText" },
    { ThemeToken::Accent, "Accent" },
    { ThemeToken::Success, "Success" },
    { ThemeToken::Warning, "Warning" },
    { ThemeToken::Danger, "Danger" },
    { ThemeToken::SliderFill, "SliderFill" },
    { ThemeToken::SelectionBg, "SelectionBg" },
    { ThemeToken::SelectedBg, "SelectedBg" },
} };

ThemeDef MakeTheme(const char* name, const char* label, bool dark,
                   std::initializer_list<std::pair<ThemeToken, const char*>> colors) {
    ThemeDef def;
    def.name = name;
    def.label = label;
    def.dark = dark;
    for (const auto& [token, hex] : colors) {
        def.color[static_cast<size_t>(token)] = Color::Hex(hex);
    }
    return def;
}

std::vector<ThemeDef> BuildBuiltinThemes() {
    std::vector<ThemeDef> out;

    // ---------------------------------------------------------------
    // 1) C# WPF / WinForms 默认观感（经典 Windows 灰）★ 默认
    //    纯灰阶：不用任何彩色（蓝/绿/橙/红全部换掉）。
    //    Form BackColor = Control #F0F0F0；Button = Control 浅灰底 + 黑字；
    //    GroupBox 细灰边框；图片区深灰。
    //
    //    语义色（Success/Warning/Danger）靠"视觉重量"区分，不靠色相：
    //    Danger 最重（纯黑）、Warning 次之（中深灰）、Success 最轻（深灰）。
    //    单色 UI 的通行做法 —— 严重程度用对比度表达。
    //
    //    Track 特意加深到 #9A9A9A：Slider 的把手是 CardBg(#F0F0F0)，
    //    CardBg 和 WindowBg 同色，轨道太浅会把把手"吞掉"（实测坑）。
    // ---------------------------------------------------------------
    out.push_back(MakeTheme("csharp-default", "C# WPF 默认（经典 Windows 灰）", false, {
        { ThemeToken::WindowBg, "#F0F0F0" },
        { ThemeToken::CardBg, "#F0F0F0" },
        { ThemeToken::CardBorder, "#A0A0A0" },
        { ThemeToken::Divider, "#D0D0D0" },
        { ThemeToken::PopoverBg, "#FFFFFF" },
        { ThemeToken::ChipBg, "#EDEDED" },      // 比 Accent(#E1E1E1) 浅：区分 RadioGroup/Tab 的选中与未选中
        { ThemeToken::ChipHover, "#BEE6FD" },      // WPF Aero2 hover 渐变中段（#EAF6FD→#A7D9F5）；取顶部色太淡，在 #F0F0F0 上看不出
        { ThemeToken::HoverBg, "#BEE6FD" },        // 同上
        { ThemeToken::Track, "#9A9A9A" },      // 深灰凹槽：让 CardBg 的把手可见
        { ThemeToken::ImageBg, "#2B2B2B" },
        { ThemeToken::TextPrimary, "#000000" },
        { ThemeToken::TextSecondary, "#404040" },
        { ThemeToken::TextMuted, "#808080" },
        { ThemeToken::AccentText, "#000000" },
        { ThemeToken::Accent, "#E1E1E1" },     // WinForms 按钮：浅灰底 + 黑字
        { ThemeToken::Success, "#4A4A4A" },    // 语义色 → 灰阶（重量分级）
        { ThemeToken::Warning, "#707070" },
        { ThemeToken::Danger, "#000000" },     // 最重
        { ThemeToken::SliderFill, "#00000000" },  // alpha=0 = 继承 Accent（原来是硬编码 #0078D7）
        { ThemeToken::SelectedBg, "#CCCCCC" },   // 选中项底：vs WindowBg #F0F0F0 差 36/255
        { ThemeToken::SelectionBg, "#B3D9FF" },  // 文本选中底：不透明浅蓝（叠 0.55 透明度是差 8/255 的元凶）
    }));

    // ---------------------------------------------------------------
    // 2) VS Code Dark 克制风（对齐 Chat 项目的 Core/Themes/Dark.xaml）
    //    结构色值取自该项目的 Brush.* 资源；**强调色与语义色改为灰阶**
    //    （原 Accent #0078D4 / Success #3FB950 / Warning #D29922 / Error #F14C4C 全部换掉）。
    //
    //    深色主题下分级方向相反：Danger 用最亮（白）、Warning 次之、Success 最弱，
    //    这样"最严重的"在深底上最跳。
    // ---------------------------------------------------------------
    out.push_back(MakeTheme("vscode-dark", "深色 (VS Code)", true, {
        { ThemeToken::WindowBg, "#181818" },    // Surface.Chrome
        { ThemeToken::CardBg, "#1E1E1E" },      // Surface.Editor
        { ThemeToken::CardBorder, "#3A3A3A" },  // Border.Default
        { ThemeToken::Divider, "#2B2B2B" },     // Border.Subtle
        { ThemeToken::PopoverBg, "#252526" },   // Surface.Panel
        { ThemeToken::ChipBg, "#2A2A2A" },      // Surface.Raised
        { ThemeToken::ChipHover, "#4A4A4A" },   // 悬停=提亮：必须同时亮于 ChipBg(#2A2A2A) 和 Accent(#3A3A3A)，否则按钮悬停看不出
        { ThemeToken::HoverBg, "#232323" },     // Surface.RowHover
        { ThemeToken::Track, "#4A4A4A" },       // 比 Surface.Active 亮：让 CardBg 的把手可见
        { ThemeToken::ImageBg, "#141414" },     // Surface.Sunken
        { ThemeToken::TextPrimary, "#D4D4D4" }, // Text.Primary
        { ThemeToken::TextSecondary, "#9D9D9D" }, // Text.Secondary
        { ThemeToken::TextMuted, "#6E6E6E" },   // Text.Tertiary
        { ThemeToken::AccentText, "#FFFFFF" },  // 灰底上用白字
        { ThemeToken::Accent, "#3A3A3A" },      // 原 #0078D4 → 中深灰（按钮/选中底）
        { ThemeToken::Success, "#9D9D9D" },     // 语义色 → 灰阶（重量分级）
        { ThemeToken::Warning, "#C8C8C8" },
        { ThemeToken::Danger, "#FFFFFF" },      // 最亮，最醒目
        { ThemeToken::SliderFill, "#00000000" },  // alpha=0 = 继承 Accent（原来是硬编码 #007ACC）
        { ThemeToken::SelectedBg, "#4A4A4A" },   // 选中项底：vs WindowBg #252526 差 37/255
        { ThemeToken::SelectionBg, "#264F78" },  // 文本选中底：VS Code 选区蓝
    }));

    return out;
}

} // namespace

const char* TokenName(ThemeToken t) {
    const auto i = static_cast<size_t>(t);
    return i < kTokenNames.size() ? kTokenNames[i].name : "None";
}

bool ParseToken(std::string_view name, ThemeToken& out) {
    for (const auto& e : kTokenNames) {
        if (e.token == ThemeToken::None) continue;
        if (name == e.name) {
            out = e.token;
            return true;
        }
    }
    return false;
}

namespace theme {

bool TryTokenByName(std::string_view name, ThemeToken& out) {
    // 大小写不敏感：XML 作者可能写 cardbg / CardBg
    std::string lower;
    lower.reserve(name.size());
    for (char c : name) lower.push_back(static_cast<char>(::tolower(static_cast<unsigned char>(c))));

    for (const auto& e : kTokenNames) {
        if (e.token == ThemeToken::None) continue;
        std::string en = e.name;
        for (auto& c : en) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
        if (lower == en) {
            out = e.token;
            return true;
        }
    }
    return false;
}

bool TryParseColor(std::string_view text, Color& out) {
    if (text.empty()) return false;

    ThemeToken token;
    if (TryTokenByName(text, token)) {
        out = Tok(token);
        return true;
    }

    if (text[0] == '#' || (text.size() >= 6 && ::isxdigit(static_cast<unsigned char>(text[0])))) {
        out = Color::Hex(text);
        return true;
    }
    return false;
}

namespace {
// 非 const：外部 theme.xml 加载后要往里加（同名覆盖）。
// 注册只发生在启动期和热重载时，单线程访问，不加锁。
std::vector<ThemeDef> g_themes = BuildBuiltinThemes();
// 空 = 尚未显式切换，Current() 会回退到 DefaultName()。
// 不要在这里再写一遍默认主题名 —— 默认主题只由 DefaultName() 一处定义。
std::string g_currentName;

const ThemeDef* Find(std::string_view name) {
    for (const auto& t : g_themes) {
        if (t.name == name) return &t;
    }
    return nullptr;
}
} // namespace

const std::vector<ThemeDef>& All() { return g_themes; }

const ThemeDef& Current() {
    // g_currentName 为空（未显式切换）→ 用 DefaultName()。
    // 单一事实来源：默认主题只在 DefaultName() 定义，这里不重复。
    if (const ThemeDef* t = Find(g_currentName)) return *t;
    if (const ThemeDef* d = Find(DefaultName())) return *d;
    return g_themes.front();
}

bool Apply(std::string_view name) {
    if (!Find(name)) return false;
    g_currentName.assign(name);
    return true;
}

Color Tok(ThemeToken t) { return Current().Get(t); }

void RegisterTheme(const ThemeDef& def) {
    if (def.name.empty()) return;
    for (auto& t : g_themes) {
        if (t.name == def.name) {
            t = def;  // 同名覆盖：热重载改主题文件走这条路
            return;
        }
    }
    g_themes.push_back(def);
}

const char* DefaultName() { return "csharp-default"; }

} // namespace theme
} // namespace wp