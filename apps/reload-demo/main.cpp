// P8-3 验证：局部重建热重载（按 id 复用运行时状态）。
//
// 验收：点列表第 5 项 → 在输入框打字 → 改 layout.xml 存盘 →
//       列表选中项仍是第 5 项，输入框内容和光标位置都还在。
//
// 开发期请用 --layout=<源目录>/apps/reload-demo/layout.xml：
//   默认读 exe 同目录的副本（双击能跑），但**改源目录的源文件才有意义**——
//   改 build 目录下的副本会跟源目录漂移。这就是把解析抽到 common/app_args.h 的原因。
#include "platform/win32/host.h"

#include "common/app_args.h"
#include "ui/element.h"

#include <windows.h>

#include <string>

namespace {

// 回退路径：exe 同目录的 layout.xml（打包后的部署形态）
std::string DefaultLayoutPath() {
    return wplite_demo::ExeDir() + "layout.xml";
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    if (!sawLayout) {
        // 没给 --layout= 就回退到 exe 同目录（仍然走外部文件路径，热重载可用）
        options.layoutPath = DefaultLayoutPath();
    }
    // layout.xml 里写了 theme="ocean-blue"，需要先加载它的定义。
    // 主题文件始终跟着"布局文件所在的目录"走，这样 --layout= 指到源目录时主题也对得上。
    {
        std::string t = options.layoutPath;
        const size_t p = t.find_last_of("\\/");
        if (p != std::string::npos) t.resize(p + 1);
        options.themePath = t + "themes/ocean-blue.xml";
    }
    return wp::RunApp(options);
}
