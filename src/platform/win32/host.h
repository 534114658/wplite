// Win32 宿主：窗口、消息循环、DPI、输入分发、XML 热重载。
#pragma once

#include "core/base.h"

#include <functional>
#include <string>

namespace wp {

class Element;

struct AppOptions {
    // 布局源码（编译期嵌进 exe 的 XML 字符串）。优先级最高，双击即跑、零外部依赖。
    std::string layoutSource;
    // 空 = 使用框架内置布局 / 或 layoutSource
    // 非空 = 读取指定 XML 并启用热重载（开发期用，显式指定才会走这条路）
    std::string layoutPath;

    // 外部主题文件路径（--theme-file=themes/my.xml）。非空时先加载它，
    // 之后 theme 名才能引用它定义的主题。会跟着 mtime 热重载。
    std::string themePath;
    // 空 = 用 XML 根节点的 theme 属性（再退到默认主题）
    // 非空 = 命令行强制覆盖（--theme=csharp-default 等）
    std::string theme;

    // 窗口外观（对应 wp::Window::Frameless / CornerRadius）。
    // frameless=true：无系统标题栏/边框，标题栏由布局自绘（见 Window::BeginDragMove / Minimize / Maximize）。
    bool frameless = false;
    f32 cornerRadius = 0.0f;   // 仅 frameless 生效：>0 请求 Win11 圆角

    // 布局（含热重载重建）完成后调用：应用在此把 ViewModel 挂到根元素
    //   root->SetDataContext(&vm);
    std::function<void(Element* root)> onLayoutLoaded;
};

int RunApp(const AppOptions& options);

} // namespace wp
