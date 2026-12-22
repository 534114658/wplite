// 兼容层：把老的函数式入口 RunApp(AppOptions) 映射到 Window + Application 对象模型。
//
// 新代码请直接用 wp::Window / wp::Application（见 platform/win32/window.h）。
// 这个文件保留是为了让现有 demo 的 main.cpp 不必改写。
//
// 主题切换快捷键 F2 也放在这里 —— 因为它是**宿主的交互决策**，不是库能力：
// 库只提供 Application::SetTheme(name)，谁想绑什么键、要不要绑，由宿主自己定。
// 这个文件正好充当"示例宿主"的角色。
#include "platform/win32/host.h"

#include "wplite_layout_xml.h"
#include "platform/win32/application.h"
#include "platform/win32/window.h"
#include "theme/theme.h"
#include "theme/theme_file.h"
#include "ui/element.h"

#include <windows.h>

#include <string>

namespace wp {

namespace {

// 手动子类化（不引 commctrl，避免给所有用户加链接依赖）。
// 注意 wplite 用 GWLP_USERDATA 存内部 Impl*，这里只替换 WNDPROC，互不干扰。
WNDPROC g_origWndProc = nullptr;

// 循环到下一个内置主题 —— "下一个是谁" 由宿主自己算，库只接受明确的主题名
bool CycleToNextTheme() {
    auto* app = Application::Current();
    if (!app) return false;
    const auto& all = theme::All();
    if (all.empty()) return false;

    size_t idx = 0;
    const std::string cur = app->ThemeName();
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].name == cur) {
            idx = i;
            break;
        }
    }
    return app->SetTheme(all[(idx + 1) % all.size()].name);
}

LRESULT CALLBACK ThemeHotkeyProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_F2) {
        if (CycleToNextTheme()) return 0; // 切成功就吃掉，避免系统响一声
    }
    return CallWindowProcW(g_origWndProc, hwnd, msg, wp, lp);
}

// 给窗口挂上 F2 切主题（示例宿主行为）
void InstallThemeHotkey(Window& window) {
    HWND hwnd = static_cast<HWND>(window.Handle());
    if (!hwnd || g_origWndProc) return; // 单窗口场景，挂一次就够
    g_origWndProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
    if (g_origWndProc) SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ThemeHotkeyProc));
}

} // namespace

int RunApp(const AppOptions& options) {
    // 先建 Application：窗口销毁时它要知道用哪种退出策略
    Application app;
    Window window;

    // 外部主题文件必须在加载布局之前读完：
    // 布局根节点的 theme="xxx" 可能指向这个文件里定义的配色，晚一步就找不到。
    if (!options.themePath.empty()) {
        std::string err;
        if (!theme::LoadThemeFile(options.themePath, err)) {
            LogInfo("[wp] 主题文件加载失败：%s", err.c_str());
        }
    }

    // 布局优先级：内嵌字符串 > 外部文件 > 框架内置默认布局
    if (!options.layoutSource.empty()) {
        window.LoadXml(options.layoutSource);
    } else if (!options.layoutPath.empty()) {
        window.LoadXmlFile(options.layoutPath);
    } else {
        window.LoadXml(kDefaultLayoutXml);
    }

    // 布局每次（重新）加载后触发
    if (options.onLayoutLoaded) {
        auto cb = options.onLayoutLoaded;
        window.OnLayoutLoaded([cb](Element* root) { cb(root); });
    }

    window.Frameless = options.frameless;
    if (options.frameless) window.CornerRadius = options.cornerRadius;
    window.Show();

    if (!window.IsLoaded()) {
        // 布局失败：窗口可能是空的，错误已在 LastError()
        LogInfo("[wp] 布局未加载：%s", window.LastError().c_str());
    }

    // 命令行 --theme= 优先于 XML 根节点的 theme 属性
    if (!options.theme.empty()) {
        if (!app.SetTheme(options.theme)) {
            std::string names;
            for (const auto& t : theme::All()) {
                if (!names.empty()) names += ", ";
                names += t.name;
            }
            LogInfo("[wp] 未知主题 \"%s\"（可用：%s）", options.theme.c_str(), names.c_str());
        }
    }

    InstallThemeHotkey(window); // 示例宿主的 F2 绑定（库本身不含任何快捷键）

    app.MainWindow = &window;
    return app.Run();
}

} // namespace wp
