// Grid 布局验证：三尺寸混合 + 跨行跨列。
//
// 界面在 apps/grid-demo/layout.xml —— 没有任何代码逻辑，纯粹验证布局能力：
//   rows="Auto,*,Auto"   第一行按内容、第二行吃剩余、第三行按内容
//   cols="Auto,*,140"    第一列按内容、第二列吃剩余、第三列固定 140
//   行 0 的 ComboBox 跨 2 列；行 2 的按钮条跨 3 列
//   行 1 的中间格子里又嵌了一个 Grid（嵌套验证）
#include "platform/win32/host.h"
#include "common/app_args.h"

#include <windows.h>

#include "grid_demo_layout_xml.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = griddemo::kLayoutXml;
    return wp::RunApp(options);
}
