// 参数配置面板 Demo 入口。
//
// 默认行为：界面来自编译期嵌入 exe 的内置布局，双击就能跑，不需要任何外部文件。
//
// 常用参数：
//   --layout=<路径>     读外部 XML 并开启热重载（开发期用）
//   --theme=<主题名>    覆盖 XML 里的主题（csharp-default / vscode-dark）
// 运行中按 F2 循环切换主题。
#include "platform/win32/host.h"

#include "common/app_args.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    return wp::RunApp(options);
}
