// P6 验证：外部 theme.xml + 热重载 + 样式模板。
//
// 三个验收点：
//   1. themes/ocean-blue.xml 里改 Accent → 所有控件（按钮、滑块轨道、选中底）同步变色
//   2. 改文件存盘 → 0.5 秒内界面跟着变，不用重启、不用重编译
//   3. layout.xml 里的 <Style> 与主题共存：样式管形状，主题管颜色
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "core/base.h"
#include "theme/theme.h"
#include "theme/theme_file.h"
#include "ui/element.h"

#include <windows.h>
#include <shellapi.h>  // CommandLineToArgvW

#include <string>

#include "theme_demo_layout_xml.h"

namespace {

// 主题文件 mtime 轮询。1 秒查一次，比 layout 的 0.2 秒慢一点 ——
// 调配色是"看整体感觉"的事，不需要逐字符反馈；而且改一个色值要看的
// 是整个面板的观感，不是某个数字的即时响应。
std::wstring g_themeFilePath;
// 热重载要刷新整棵树：theme::Apply 只换当前主题这个名字，
// 控件属性里存的还是上一次解析出的色值，必须 RefreshTheme 才会重新取令牌。
wp::Element* g_root = nullptr;
FILETIME g_lastWrite{};
UINT_PTR g_timer = 0;

FILETIME GetWriteTime(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return {};
    return data.ftLastWriteTime;
}

bool TimeEquals(const FILETIME& a, const FILETIME& b) {
    return a.dwLowDateTime == b.dwLowDateTime && a.dwHighDateTime == b.dwHighDateTime;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    // --theme-file= 优先；否则用 exe 同目录的 themes/ocean-blue.xml
    std::wstring themePath;
    int argc = 0;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i < argc; ++i) {
            if (wcsncmp(argv[i], L"--theme-file=", 13) == 0) themePath = argv[i] + 13;
        }
        LocalFree(argv);
    }
    if (themePath.empty()) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(hInst, exe, MAX_PATH);
        std::wstring dir(exe);
        const size_t slash = dir.find_last_of(L'\\');
        if (slash != std::wstring::npos) dir.resize(slash);
        themePath = dir + L"\\themes\\ocean-blue.xml";
    }

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = themedemo::kLayoutXml;
    // 命令行给了 --theme 就以命令行为准（深色主题是重点场景，必须能一键切）
    if (options.theme.empty()) {
        // ToUtf8：LoadThemeFile 收的是窄字符串路径
        const int need = WideCharToMultiByte(CP_UTF8, 0, themePath.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<size_t>(need > 0 ? need - 1 : 0), '\0');
        if (need > 0) WideCharToMultiByte(CP_UTF8, 0, themePath.c_str(), -1, utf8.data(), need, nullptr, nullptr);
        options.themePath = utf8;
        // 布局里写 theme="ocean-blue"，会引用上面这个文件定义的主题
        options.theme = "ocean-blue";
    }

    options.onLayoutLoaded = [themePath](wp::Element* root) {
        g_root = root;
        // 每次布局加载后重挂定时器：热重载重建树不影响主题轮询
        g_themeFilePath = themePath;
        g_lastWrite = GetWriteTime(themePath);
        if (g_timer == 0) {
            g_timer = SetTimer(nullptr, 0, 1000, [](HWND, UINT, UINT_PTR, DWORD) {
                const FILETIME now = GetWriteTime(g_themeFilePath);
                if (TimeEquals(now, g_lastWrite)) return;
                g_lastWrite = now;
                std::string err;
                if (wp::theme::LoadThemeFile([&] {
                        const int need = WideCharToMultiByte(CP_UTF8, 0, g_themeFilePath.c_str(), -1, nullptr, 0,
                                                             nullptr, nullptr);
                        std::string u(static_cast<size_t>(need > 0 ? need - 1 : 0), '\0');
                        if (need > 0)
                            WideCharToMultiByte(CP_UTF8, 0, g_themeFilePath.c_str(), -1, u.data(), need, nullptr,
                                                nullptr);
                        return u;
                    }(),
                    err)) {
                    // 重新 Apply 一次当前主题名，触发整棵树刷新令牌
                    wp::theme::Apply(wp::theme::Current().name);
                    // 关键：Apply 只改了当前主题名，控件属性里还是旧色值。
                    // 必须 RefreshTheme 递归重新解析令牌，否则只有每次绘制都现查令牌的地方会变
                    // （列表选中底就是这么实现的），按钮底色这类缓存过的属性不会动。
                    if (g_root) g_root->RefreshTheme();
                    wp::LogInfo("[theme] 热重载完成，界面已刷新 \"%s\"", wp::theme::Current().name.c_str());                } else {
                    wp::LogInfo("[theme] 热重载失败（保留旧配色）：%s", err.c_str());
                }
            });
        }
    };

    return wp::RunApp(options);
}
